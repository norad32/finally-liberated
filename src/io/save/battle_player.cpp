#include "io/save/battle_player.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "io/save/battle_detachment.hpp"
#include "io/save/company_header.hpp"
#include "io/save/player_header.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

struct DeploymentTotals
{
    std::array<int, map_limits::detachmentSlots> indices{};
    int deployed{};
    int detachment{};
    int points{};
    int lostPoints{};
};

void writeCompanyDetachments(Writer & writer, const Session & session, int side, int company)
{
    const auto & cards = session.armies.at(side).cards;
    std::array<int, map_limits::detachmentSlots> indices{};
    size_t count = 0;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if ((cards.at(i) != nullptr) && std::cmp_equal(session.armies.at(side).company.at(i), company))
        {
            indices.at(count++) = i;
        }
    }

    const auto detachments = std::span{indices}.first(count);
    writeCompanyHeader(writer, session, side, company, detachments);

    for (const int index : detachments)
    {
        writeBattleDetachment(writer, session, side, index, *cards.at(index));
    }
}

void writePlayer(Writer & writer, const Session & session, int side)
{
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const bool editable = (quick && isHuman(session, side)) || ((session.forceCount != 0) && (side == session.viewer));
    writePlayerHeader(writer, session, side, armyEdge(session, side));

    // Loading compacts the tactical companies, not the original roster.
    for (int i = 0; i < 4; i++)
    {
        if (editable && !session.restored)
        {
            if ((session.armies.at(side).roster.mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= session.armies.at(side).companies)
        {
            break;
        }

        writeCompanyDetachments(writer, session, side, i);
    }
}

bool readCompany(SaveReader & reader,
                 Game & game,
                 int side,
                 bool ai,
                 unsigned company,
                 unsigned compact,
                 DeploymentTotals & totals)
{
    Session & session = game.session;
    const auto header = readCompanyHeader(reader, session, company, compact);

    if (!header)
    {
        return false;
    }

    const auto [count, heading] = *header;

    for (unsigned j = 0; j < count; j++, totals.detachment++)
    {
        const int index = totals.detachment;
        const Place place{reader, "detachment", index + 1};
        auto & assigned = session.armies.at(side).company.at(index);

        if (!ai && (assigned != company))
        {
            return false;
        }

        assigned = compact;

        if ((totals.deployed != 0) && (index >= totals.deployed))
        {
            return false;
        }

        const DetachmentSlot slot{
            .side = side,
            .index = index,
            .rosterIndex = totals.deployed != 0 ? totals.indices.at(index) : index,
        };
        const auto lost = readBattleDetachment(reader, session, game.catalog, game.rng, slot);

        // Earlier detachments on a regional strip may face a different direction.
        if (!lost || ((j + 1 == count) && std::cmp_not_equal(session.armies.at(side).anchors.at(index).facing, heading)))
        {
            return reader.reject(LoadFailure::Damaged, "its values don't fit");
        }

        totals.lostPoints += *lost;
        totals.points += session.armies.at(side).baseline.at(index);
    }

    return true;
}

bool readCompanies(SaveReader & reader, Game & game, int side, const PlayerHeader & header, DeploymentTotals & totals)
{
    const Session & session = game.session;
    const bool sparse = (header.quick && isHuman(session, side)) || ((session.forceCount != 0) && !header.ai);
    unsigned compact = 0;

    for (unsigned i = 0; i < 4; i++)
    {
        if (sparse)
        {
            if ((session.armies.at(side).roster.mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= header.companies)
        {
            break;
        }

        if (!readCompany(reader, game, side, header.ai, i, compact, totals))
        {
            return false;
        }

        compact++;
    }

    return true;
}

bool validDeployment(const Session & session, int side, const PlayerHeader & header, const DeploymentTotals & totals)
{
    const auto & cards = session.armies.at(side).cards;

    if ((totals.detachment == 0) || ((totals.deployed != 0) && (totals.detachment != totals.deployed)) ||
        ((totals.detachment < board::detachmentSlots) && !header.ai && (cards.at(totals.detachment) != nullptr)))
    {
        return false;
    }

    return (header.points >= 0) && (header.points <= totals.points) &&
           ((session.round != 1) || (session.turn != 0) || (header.points == std::max(0, totals.points - totals.lostPoints)));
}

bool readPlayer(SaveReader & reader, Game & game, int side)
{
    Session & session = game.session;
    const auto header = readPlayerHeader(reader, session, side);

    if (!header)
    {
        return false;
    }

    DeploymentTotals totals;

    if (header->ai && (session.forceCount != 0))
    {
        // Use deployed strength, not the surviving score. In a counterattack
        // the AI buys first, before the human contributes to the cap.
        const auto & baseline = session.armies.front().baseline;
        const int strength = side != 0 ? std::accumulate(baseline.begin(), baseline.end(), 0) : 0;
        totals.deployed = deploymentCards(&game, &battleRegion(session)->enemy, strength, totals.indices);

        if (totals.deployed == 0)
        {
            return false;
        }
    }

    if (!readCompanies(reader, game, side, *header, totals) || !validDeployment(session, side, *header, totals))
    {
        return false;
    }

    session.armies.at(side).points = header->points;
    return !reader.failed;
}

} // namespace

void writePlayers(Writer & writer, const Session & session)
{
    put32(&writer, session.armyCount);

    for (int side = 0; side < session.armyCount; side++)
    {
        writePlayer(writer, session, side);
    }
}

bool readPlayers(SaveReader & reader, Game & game)
{
    Session & session = game.session;
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const unsigned armies = dword(&reader);

    if ((armies < 2) || (armies > (quick ? session.armies.size() : 2)))
    {
        return reader.reject(LoadFailure::Damaged, "{} armies", armies);
    }

    session.armyCount = static_cast<int>(armies);

    if ((session.turn >= session.armyCount) || std::ranges::any_of(std::span{session.armies}.subspan(armies), &Army::human))
    {
        return false;
    }

    for (int side = 0; side < session.armyCount; side++)
    {
        const Place place{reader, "army", side + 1};

        if (!readPlayer(reader, game, side))
        {
            return reader.reject(LoadFailure::Damaged, "its values don't fit");
        }
    }

    return true;
}

} // namespace save_io
