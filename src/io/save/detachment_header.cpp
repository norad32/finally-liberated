#include "io/save/detachment_header.hpp"
#include "fl/battle.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

namespace save_io
{

namespace
{

constexpr unsigned emptyDetachment = 0x40U;
constexpr unsigned parkedDetachment = 0x200000U;
constexpr unsigned detachmentState = parkedDetachment | slot_rules::spent;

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

bool countUnits(DetachmentHeader & header, const MatchState & match, DetachmentContext context)
{
    // Never rewind: returning to an earlier type would split its run.
    auto * run = header.runs.begin();

    for (int i = 0; i < match.count; i++)
    {
        const Unit & unit = match.units.at(i);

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

    header.count += match.vacancies.at(context.side).at(context.index);
    return (header.count == 0) == ((header.flags & emptyDetachment) != 0U);
}

bool assignSlot(Session & session,
                DetachmentContext context,
                int rosterIndex,
                int slot,
                const DetachmentCard & card,
                bool computer)
{
    const int side = context.side;
    const int index = context.index;
    auto & cards = side != 0 ? session.opponent : session.local;
    const auto & companies = session.detachmentCompany.at(side);
    const bool quick = (session.flags & match_flag::quickBattle) != 0;

    if (!computer)
    {
        const int expected = side != 0 ? session.enemyDetachmentSlot.at(index) : session.localDetachmentSlot.at(index);

        if ((cards.at(index) != &card) || (expected != slot))
        {
            return false;
        }
    }
    else if (!quick)
    {
        const Regiment & enemy = battleRegion(&session)->enemy;

        if ((rosterIndex >= enemy.detachmentCount) || std::cmp_not_equal(slot, enemy.slots.at(rosterIndex)) ||
            (enemy.keys.at(rosterIndex) != card.key) || (enemy.company.at(rosterIndex) != companies.at(index)))
        {
            return false;
        }
    }

    if (side != 0)
    {
        if (quick && (index != 0) && (companies.at(index - 1) == companies.at(index)) &&
            std::cmp_less_equal(slot, session.enemyDetachmentSlot.at(index - 1)))
        {
            return false;
        }

        session.enemyDetachmentSlot.at(index) = static_cast<uint8_t>(slot);
    }
    else
    {
        session.localDetachmentSlot.at(index) = slot;
    }

    cards.at(index) = &card;
    return true;
}

int deploymentPoints(MatchState & match,
                     DetachmentContext context,
                     const DetachmentCard & card,
                     bool computer,
                     DetachmentHeader & header)
{
    if (computer || (match.force_count == 0))
    {
        return card.price;
    }

    // Vacancies count towards size, but not towards the suppression baseline.
    const PlayerRoster & roster = match.roster.at(context.side);
    const unsigned live = roster.live.at(context.index);
    int points = 0;

    for (int i = 0; i < card.count; i++)
    {
        const UnitType * type = card.unitTypes.at(i);

        if ((live & regiment_field::unitBit(i)) != 0U)
        {
            points += type->price;
        }
        else
        {
            // collectUnitTypes has already assigned every card entry to a run.
            std::ranges::find(header.runs, type, &UnitRun::type)->capacity--;
        }
    }

    match.vacancies.at(context.side).at(context.index) = card.count - roster.strength.at(context.index);
    return points;
}

bool readRuns(Reader & reader, DetachmentHeader & header, int vacancies)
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

bool writeDetachmentHeader(Writer & writer, const MatchState & match, DetachmentContext context, const DetachmentCard & card)
{
    const auto [side, index, experience] = context;
    const int slot = side != 0 ? match.enemyDetachmentSlot.at(index) : match.localDetachmentSlot.at(index);
    DetachmentHeader header{.flags = match.detachmentFlags.at(side).at(index)};

    if (!collectUnitTypes(header, card) || !countUnits(header, match, context) || (header.count > card.count))
    {
        return false;
    }

    put16(&writer, board::heading(match.anchors.at(side).at(index).facing));
    put16(&writer, header.count);
    put16(&writer, 1);
    put16(&writer, slot_rules::formationWidth);
    put32(&writer, header.flags);
    put16(&writer, side);
    put16(&writer, slot);
    put16(&writer, 0);
    put16(&writer, match.baseline.at(side).at(index));
    put16(&writer, experience);
    put16(&writer, match.losses.at(side).at(index));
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

std::optional<DetachmentHeader>
readDetachmentHeader(Reader & reader, Session & session, const Catalog & catalog, DetachmentContext context, int rosterIndex)
{
    const auto [side, index, experience] = context;
    const int facing = word(&reader);
    DetachmentHeader header{.count = word(&reader)};

    if ((facing > slot_rules::lastHeading) || (word(&reader) != 1) || (word(&reader) != slot_rules::formationWidth))
    {
        return std::nullopt;
    }

    header.flags = dword(&reader);

    if (((header.flags & ~detachmentState) != (header.count == 0 ? emptyDetachment : 0U)) ||
        std::cmp_not_equal(word(&reader), side))
    {
        return std::nullopt;
    }

    session.detachmentFlags.at(side).at(index) = header.flags;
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

    auto & losses = session.losses.at(side).at(index);
    losses = binary::signedWord(&reader);

    if (losses < 0)
    {
        return std::nullopt;
    }

    const DetachmentCard * card = findDetachmentCard(&catalog, word(&reader));
    const bool computer = (side != session.owner) && !session.hotseat;

    if ((card == nullptr) || (card->count == 0) || (header.count > card->count) || (baseline == 0) ||
        !assignSlot(session, context, rosterIndex, slot, *card, computer))
    {
        return std::nullopt;
    }

    constexpr unsigned aircraftMask = unit_type_flag::kindMask | unit_type_flag::strikeCraft;
    constexpr unsigned strikeAircraft = unit_type_flag::aircraft | unit_type_flag::strikeCraft;
    const bool strike = ((computer && (session.force_count != 0)) || ((session.flags & match_flag::quickBattle) != 0)) &&
                        ((card->unitTypes.front()->flags & aircraftMask) == strikeAircraft);

    if ((((header.flags & parkedDetachment) != 0U) != strike) || !collectUnitTypes(header, *card) ||
        (deploymentPoints(session, context, *card, computer, header) != baseline))
    {
        return std::nullopt;
    }

    session.baseline.at(side).at(index) = static_cast<int16_t>(baseline);
    // Only the facing is serialized. Unit positions are restored separately.
    session.anchors.at(side).at(index).facing = facing;

    if (!readRuns(reader, header, session.vacancies.at(side).at(index)))
    {
        return std::nullopt;
    }

    return header;
}

} // namespace save_io
