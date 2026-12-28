#include "io/save/detachment_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace save_io
{

namespace
{

constexpr unsigned detachmentState = detachment_flag::parked | detachment_flag::spent;

// The card determines the order, including types with no survivors.
bool collectUnitTypes(DetachmentHeader & header, const DetachmentCard & card)
{
    for (int i = 0; i < card.count; i++)
    {
        const UnitType * type = card.unitTypes.at(i);
        auto * const run = std::ranges::find_if(
            header.runs, [type](const UnitRun & item) { return (item.type == nullptr) || (item.type == type); });

        if ((run == header.runs.end()) || (type == nullptr))
        {
            return false;
        }

        run->type = type;
        run->capacity++;
    }

    return true;
}

bool countUnits(DetachmentHeader & header, const Session & session, DetachmentContext context)
{
    // Never rewind: returning to an earlier type would split its run.
    auto * run = header.runs.begin();

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if ((unit.side != context.side) || (unit.detachment != context.index) || unit.detached)
        {
            continue;
        }

        run = std::ranges::find(run, header.runs.end(), unit.unitType, &UnitRun::type);

        if ((run == header.runs.end()) || (run->live >= run->capacity))
        {
            return false;
        }

        run->live++;
        header.count++;
    }

    header.count += session.armies.at(context.side).vacancies.at(context.index);
    return (header.count == 0) == ((header.flags & detachment_flag::empty) != 0U);
}

bool assignSlot(Session & session, DetachmentContext context, int rosterIndex, int slot, const DetachmentCard & card, bool ai)
{
    const int side = context.side;
    const int index = context.index;
    Army & army = session.armies.at(side);
    const auto & companies = army.company;
    const bool quick = (session.flags & session_flag::quickBattle) != 0;

    if (!ai)
    {
        if ((army.cards.at(index) != &card) || (army.slots.at(index) != slot))
        {
            return false;
        }
    }
    else if (!quick)
    {
        const Regiment & enemy = battleRegion(session)->enemy;

        if ((rosterIndex >= enemy.detachmentCount) || std::cmp_not_equal(slot, enemy.slots.at(rosterIndex)) ||
            (enemy.keys.at(rosterIndex) != card.key) || (enemy.company.at(rosterIndex) != companies.at(index)))
        {
            return false;
        }
    }

    if ((side != 0) && quick && (index != 0) && (companies.at(index - 1) == companies.at(index)) &&
        (slot <= army.slots.at(index - 1)))
    {
        return false;
    }

    army.slots.at(index) = slot;
    army.cards.at(index) = &card;
    return true;
}

int deploymentPoints(Session & session,
                     DetachmentContext context,
                     const DetachmentCard & card,
                     bool ai,
                     DetachmentHeader & header)
{
    if (ai || (session.forceCount == 0))
    {
        return card.price;
    }

    // Vacancies count towards size, but not towards the suppression baseline.
    const PlayerRoster & roster = session.armies.at(context.side).roster;
    const unsigned live = roster.live.at(context.index);
    int points = 0;

    for (int i = 0; i < card.count; i++)
    {
        const UnitType * type = card.unitTypes.at(i);

        if ((live & regiment_record::unitBit(i)) != 0U)
        {
            points += type->price;
        }
        else
        {
            // collectUnitTypes has already assigned every card entry to a run.
            std::ranges::find(header.runs, type, &UnitRun::type)->capacity--;
        }
    }

    session.armies.at(context.side).vacancies.at(context.index) = card.count - roster.strength.at(context.index);
    return points;
}

bool restoreRuns(LoadLog & log, const battle_file::DetachmentRecord & record, DetachmentHeader & header, int vacancies)
{
    int total = vacancies;

    for (size_t i = 0; i < header.runs.size(); i++)
    {
        UnitRun & run = header.runs.at(i);
        run.live = record.live.at(i);

        if (!log.expect("unit type", record.unitTypes.at(i), run.type != nullptr ? run.type->key : 0) ||
            !log.inRange("units of a type", run.live, 0, run.capacity))
        {
            return false;
        }

        total += static_cast<int>(run.live);
    }

    return log.expect("units", total, header.count);
}

} // namespace

std::optional<battle_file::DetachmentRecord>
captureDetachmentHeader(const Session & session, DetachmentContext context, const DetachmentCard & card)
{
    const auto [side, index, experience] = context;
    const int slot = session.armies.at(side).slots.at(index);
    DetachmentHeader header{.flags = session.armies.at(side).detachmentFlags.at(index)};

    if (!collectUnitTypes(header, card) || !countUnits(header, session, context) || (header.count > card.count))
    {
        return std::nullopt;
    }

    const Army & army = session.armies.at(side);
    battle_file::DetachmentRecord record;
    record.facing = board::heading(army.anchors.at(index).facing);
    record.units = header.count;
    record.rows = 1;
    record.columns = slot_rules::formationWidth;
    record.flags = header.flags;
    record.side = side;
    record.slot = slot;
    record.points = army.baseline.at(index);
    record.experience = experience;
    record.losses = army.losses.at(index);
    record.card = card.key;

    for (size_t i = 0; i < header.runs.size(); i++)
    {
        const UnitRun & run = header.runs.at(i);
        record.unitTypes.at(i) = run.type != nullptr ? run.type->key : 0;
        record.live.at(i) = run.live;
    }

    return record;
}

std::optional<DetachmentHeader> restoreDetachmentHeader(LoadLog & log,
                                                        const battle_file::DetachmentRecord & record,
                                                        Session & session,
                                                        const Catalog & catalog,
                                                        DetachmentContext context,
                                                        int rosterIndex)
{
    const auto [side, index, experience] = context;
    DetachmentHeader header{.count = record.units, .flags = record.flags};
    const int slot = record.slot;
    const int baseline = record.points;
    const int key = record.card;

    if (!log.inRange("facing", record.facing, 0, slot_rules::lastHeading) || !log.expect("rows", record.rows, 1) ||
        !log.expect("columns", record.columns, slot_rules::formationWidth) || !log.expect("army number", record.side, side) ||
        !log.inRange("slot", slot, 1, 4) || !log.expect("unused value", record.unused, 0))
    {
        return std::nullopt;
    }

    if ((header.flags & ~detachmentState) != (header.count == 0 ? detachment_flag::empty : 0U))
    {
        log.reject(LoadFailure::Damaged, "flags {:#x} with {} units", header.flags, header.count);
        return std::nullopt;
    }

    if (record.losses < 0)
    {
        log.reject(LoadFailure::Damaged, "losses {}", record.losses);
        return std::nullopt;
    }

    session.armies.at(side).detachmentFlags.at(index) = header.flags;
    session.armies.at(side).losses.at(index) = record.losses;
    const DetachmentCard * card = findDetachmentCard(&catalog, key);

    if (card == nullptr)
    {
        log.reject(LoadFailure::ContentMissing, "unknown detachment {}", key);
        return std::nullopt;
    }

    const bool ai = !isHuman(session, side);

    if ((card->count == 0) || !log.inRange("units", header.count, 0, card->count))
    {
        return std::nullopt;
    }

    if (!assignSlot(session, context, rosterIndex, slot, *card, ai))
    {
        log.reject(LoadFailure::Damaged, "detachment {} in slot {} isn't the one of the army", key, slot);
        return std::nullopt;
    }

    constexpr unsigned aircraftMask = unit_type_flag::classMask | unit_type_flag::strikeCraft;
    constexpr unsigned strikeAircraft = unit_type_flag::aircraft | unit_type_flag::strikeCraft;
    const bool strike = ((ai && (session.forceCount != 0)) || ((session.flags & session_flag::quickBattle) != 0)) &&
                        ((card->unitTypes.front()->flags & aircraftMask) == strikeAircraft);

    if (((header.flags & detachment_flag::parked) != 0U) != strike)
    {
        log.reject(LoadFailure::Damaged, "flags {:#x} for detachment {}", header.flags, key);
        return std::nullopt;
    }

    if ((baseline == 0) || !collectUnitTypes(header, *card) ||
        !log.expect("price", baseline, deploymentPoints(session, context, *card, ai, header)))
    {
        return std::nullopt;
    }

    session.armies.at(side).baseline.at(index) = static_cast<int16_t>(baseline);
    // Only the facing is serialized. Unit positions are restored separately.
    session.armies.at(side).anchors.at(index).facing = record.facing;

    if (!restoreRuns(log, record, header, session.armies.at(side).vacancies.at(index)))
    {
        return std::nullopt;
    }

    return header;
}

} // namespace save_io
