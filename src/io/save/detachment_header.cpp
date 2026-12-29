#include "io/save/detachment_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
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

constexpr unsigned detachmentState = detachment_flag::parked | detachment_flag::done;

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

        if ((unit.armyIndex != context.armyIndex) || (unit.detachment != context.index) || unit.detached)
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

    header.count += session.armies.at(context.armyIndex).missingUnits.at(context.index);
    return (header.count == 0) == ((header.flags & detachment_flag::empty) != 0U);
}

bool assignDetachmentSlot(Session & session,
                          DetachmentContext context,
                          int rosterIndex,
                          int detachmentSlot,
                          const DetachmentCard & card,
                          bool computerControlled)
{
    const int armyIndex = context.armyIndex;
    const int index = context.index;
    Army & army = session.armies.at(armyIndex);
    const auto & companies = army.company;
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;

    if (!computerControlled)
    {
        if ((army.cards.at(index) != &card) || (army.detachmentSlots.at(index) != detachmentSlot))
        {
            return false;
        }
    }
    else if (!quickBattle)
    {
        const Regiment & enemy = battleRegion(session)->enemy;

        if ((rosterIndex >= enemy.detachmentCount) ||
            std::cmp_not_equal(detachmentSlot, enemy.detachmentSlots.at(rosterIndex)) ||
            (enemy.keys.at(rosterIndex) != card.key) || (enemy.company.at(rosterIndex) != companies.at(index)))
        {
            return false;
        }
    }

    if ((armyIndex != 0) && quickBattle && (index != 0) && (companies.at(index - 1) == companies.at(index)) &&
        (detachmentSlot <= army.detachmentSlots.at(index - 1)))
    {
        return false;
    }

    army.detachmentSlots.at(index) = detachmentSlot;
    army.cards.at(index) = &card;
    return true;
}

int detachmentCost(Session & session,
                   DetachmentContext context,
                   const DetachmentCard & card,
                   bool computerControlled,
                   DetachmentHeader & header)
{
    if (computerControlled || (session.campaignRegimentCount == 0))
    {
        return card.cost;
    }

    // Missing units count towards size, but not towards the suppression baseline.
    const RegimentRoster & roster = session.armies.at(context.armyIndex).roster;
    const unsigned live = roster.live.at(context.index);
    int detachmentCost = 0;

    for (int i = 0; i < card.count; i++)
    {
        const UnitType * type = card.unitTypes.at(i);

        if ((live & regiment_record::unitBit(i)) != 0U)
        {
            detachmentCost += type->cost;
        }
        else
        {
            std::ranges::find(header.runs, type, &UnitRun::type)->capacity--;
        }
    }

    session.armies.at(context.armyIndex).missingUnits.at(context.index) = card.count - roster.strength.at(context.index);
    return detachmentCost;
}

bool restoreRuns(LoadLog & log, const battle_file::DetachmentRecord & record, DetachmentHeader & header, int missingUnits)
{
    int total = missingUnits;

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
    const auto [armyIndex, index, experience] = context;
    const int detachmentSlot = session.armies.at(armyIndex).detachmentSlots.at(index);
    DetachmentHeader header{.flags = session.armies.at(armyIndex).detachmentFlags.at(index)};

    if (!collectUnitTypes(header, card) || !countUnits(header, session, context) || (header.count > card.count))
    {
        return std::nullopt;
    }

    const Army & army = session.armies.at(armyIndex);
    battle_file::DetachmentRecord record;
    record.facing = board::facing(army.anchors.at(index).facing);
    record.units = header.count;
    record.rows = 1;
    record.columns = slot_rules::lineFormation;
    record.flags = header.flags;
    record.armyIndex = armyIndex;
    record.detachmentSlot = detachmentSlot;
    record.detachmentCost = army.baseline.at(index);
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
                                                        const Catalogue & catalogue,
                                                        DetachmentContext context,
                                                        int rosterIndex)
{
    const auto [armyIndex, index, experience] = context;
    DetachmentHeader header{.count = record.units, .flags = record.flags};
    const int detachmentSlot = record.detachmentSlot;
    const int baseline = record.detachmentCost;
    const int key = record.card;

    if (!log.inRange("facing", record.facing, 0, slot_rules::lastFacing) || !log.expect("rows", record.rows, 1) ||
        !log.expect("columns", record.columns, slot_rules::lineFormation) ||
        !log.expect("army number", record.armyIndex, armyIndex) || !log.inRange("detachment slot", detachmentSlot, 1, 4) ||
        !log.expect("unused value", record.unused, 0))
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

    session.armies.at(armyIndex).detachmentFlags.at(index) = header.flags;
    session.armies.at(armyIndex).losses.at(index) = record.losses;
    const DetachmentCard * card = findDetachmentCard(&catalogue, key);

    if (card == nullptr)
    {
        log.reject(LoadFailure::ContentMissing, "unknown detachment {}", key);
        return std::nullopt;
    }

    const bool computerControlled = !isHuman(session, armyIndex);

    if ((card->count == 0) || !log.inRange("units", header.count, 0, card->count))
    {
        return std::nullopt;
    }

    if (!assignDetachmentSlot(session, context, rosterIndex, detachmentSlot, *card, computerControlled))
    {
        log.reject(LoadFailure::Damaged, "detachment {} in detachment slot {} isn't the one of the army", key, detachmentSlot);
        return std::nullopt;
    }

    constexpr unsigned flyerMask = unit_type_flag::classMask | unit_type_flag::strikeCraft;
    constexpr unsigned strikeCraftFlags = unit_type_flag::flyer | unit_type_flag::strikeCraft;
    const bool parkedStrikeCraft =
        ((computerControlled && (session.campaignRegimentCount != 0)) || ((session.flags & session_flag::quickBattle) != 0)) &&
        ((card->unitTypes.front()->flags & flyerMask) == strikeCraftFlags);

    if (((header.flags & detachment_flag::parked) != 0U) != parkedStrikeCraft)
    {
        log.reject(LoadFailure::Damaged, "flags {:#x} for detachment {}", header.flags, key);
        return std::nullopt;
    }

    if ((baseline == 0) || !collectUnitTypes(header, *card) ||
        !log.expect("cost", baseline, detachmentCost(session, context, *card, computerControlled, header)))
    {
        return std::nullopt;
    }

    session.armies.at(armyIndex).baseline.at(index) = static_cast<int16_t>(baseline);
    session.armies.at(armyIndex).anchors.at(index).facing = record.facing;

    if (!restoreRuns(log, record, header, session.armies.at(armyIndex).missingUnits.at(index)))
    {
        return std::nullopt;
    }

    return header;
}

} // namespace save_io
