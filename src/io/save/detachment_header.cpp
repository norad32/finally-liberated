#include "io/save/detachment_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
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

bool readRuns(SaveReader & reader, DetachmentHeader & header, int vacancies)
{
    for (const auto & run : header.runs)
    {
        if (word(&reader) != (run.type != nullptr ? run.type->key : 0))
        {
            return false;
        }
    }

    int total = vacancies;

    for (auto & run : header.runs)
    {
        run.live = word(&reader);

        if (run.live > run.capacity)
        {
            return false;
        }

        total += static_cast<int>(run.live);
    }

    return !reader.failed && (total == header.count);
}

} // namespace

int DetachmentHeader::missingUnitPoints() const
{
    int points = 0;

    for (const auto & run : runs)
    {
        if (run.type != nullptr)
        {
            points += static_cast<int>(run.capacity - run.live) * run.type->price;
        }
    }

    return points;
}

bool writeDetachmentHeader(Writer & writer, const Session & session, DetachmentContext context, const DetachmentCard & card)
{
    const auto [side, index, experience] = context;
    const int slot = session.armies.at(side).slots.at(index);
    DetachmentHeader header{.flags = session.armies.at(side).detachmentFlags.at(index)};

    if (!collectUnitTypes(header, card) || !countUnits(header, session, context) || (header.count > card.count))
    {
        return false;
    }

    put16(&writer, board::heading(session.armies.at(side).anchors.at(index).facing));
    put16(&writer, header.count);
    put16(&writer, 1);
    put16(&writer, slot_rules::formationWidth);
    put32(&writer, header.flags);
    put16(&writer, side);
    put16(&writer, slot);
    put16(&writer, 0);
    put16(&writer, session.armies.at(side).baseline.at(index));
    put16(&writer, experience);
    put16(&writer, session.armies.at(side).losses.at(index));
    put16(&writer, card.key);

    for (const auto & run : header.runs)
    {
        put16(&writer, run.type != nullptr ? run.type->key : 0);
    }

    for (const auto & run : header.runs)
    {
        put16(&writer, run.live);
    }

    return !writer.failed;
}

std::optional<DetachmentHeader> readDetachmentHeader(SaveReader & reader,
                                                     Session & session,
                                                     const Catalog & catalog,
                                                     DetachmentContext context,
                                                     int rosterIndex)
{
    const auto [side, index, experience] = context;
    const int facing = word(&reader);
    DetachmentHeader header{.count = word(&reader)};

    if ((facing > slot_rules::lastHeading) || (word(&reader) != 1) || (word(&reader) != slot_rules::formationWidth))
    {
        return std::nullopt;
    }

    header.flags = dword(&reader);

    if (((header.flags & ~detachmentState) != (header.count == 0 ? detachment_flag::empty : 0U)) ||
        std::cmp_not_equal(word(&reader), side))
    {
        return std::nullopt;
    }

    session.armies.at(side).detachmentFlags.at(index) = header.flags;
    const int slot = word(&reader);

    if ((slot < 1) || (slot > 4) || (word(&reader) != 0U))
    {
        return std::nullopt;
    }

    const int baseline = word(&reader);

    if (std::cmp_not_equal(word(&reader), experience))
    {
        return std::nullopt;
    }

    auto & losses = session.armies.at(side).losses.at(index);
    losses = binary::signedWord(&reader);

    if (losses < 0)
    {
        return std::nullopt;
    }

    const int key = word(&reader);
    const DetachmentCard * card = findDetachmentCard(&catalog, key);

    if (card == nullptr)
    {
        reader.reject(LoadFailure::ContentMissing, "unknown detachment {}", key);
        return std::nullopt;
    }

    const bool ai = !isHuman(session, side);

    if ((card->count == 0) || (header.count > card->count) || (baseline == 0) ||
        !assignSlot(session, context, rosterIndex, slot, *card, ai))
    {
        return std::nullopt;
    }

    constexpr unsigned aircraftMask = unit_type_flag::classMask | unit_type_flag::strikeCraft;
    constexpr unsigned strikeAircraft = unit_type_flag::aircraft | unit_type_flag::strikeCraft;
    const bool strike = ((ai && (session.forceCount != 0)) || ((session.flags & session_flag::quickBattle) != 0)) &&
                        ((card->unitTypes.front()->flags & aircraftMask) == strikeAircraft);

    if ((((header.flags & detachment_flag::parked) != 0U) != strike) || !collectUnitTypes(header, *card) ||
        (deploymentPoints(session, context, *card, ai, header) != baseline))
    {
        return std::nullopt;
    }

    session.armies.at(side).baseline.at(index) = static_cast<int16_t>(baseline);
    // Only the facing is serialized. Unit positions are restored separately.
    session.armies.at(side).anchors.at(index).facing = facing;

    if (!readRuns(reader, header, session.armies.at(side).vacancies.at(index)))
    {
        return std::nullopt;
    }

    return header;
}

} // namespace save_io
