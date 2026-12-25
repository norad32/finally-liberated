#include "io/save/battle_player.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/battle_detachment.hpp"
#include "io/save/company_header.hpp"
#include "io/save/player_header.hpp"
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
    const auto & cards = side != 0 ? session.opponent : session.local;
    std::array<int, map_limits::detachmentSlots> indices{};
    size_t count = 0;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if ((cards.at(i) != nullptr) && std::cmp_equal(session.detachmentCompany.at(side).at(i), company))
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
    const bool quick = (session.flags & match_flag::quickBattle) != 0;
    const bool editable =
        (quick && ((side == 0) || session.hotseat)) || ((session.force_count != 0) && (side == session.owner));
    writePlayerHeader(writer, session, side, playerEdge(&session, side));

    // Loading compacts the tactical companies, not the original roster.
    for (int i = 0; i < 4; i++)
    {
        if (editable && !session.restored)
        {
            if ((session.roster.at(side).mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= session.companies.at(side))
        {
            break;
        }

        writeCompanyDetachments(writer, session, side, i);
    }
}

bool readCompany(Reader & reader,
                 Game & game,
                 int side,
                 bool computer,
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
        auto & assigned = session.detachmentCompany.at(side).at(index);

        if (!computer && (assigned != company))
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
        const auto lost = readBattleDetachment(reader, session, game.catalog, game.rng, slot, game.shared_turn != 0);

        // Earlier detachments on a regional strip may face a different direction.
        if (!lost || ((j + 1 == count) && std::cmp_not_equal(session.anchors.at(side).at(index).facing, heading)))
        {
            return false;
        }

        totals.lostPoints += *lost;
        totals.points += session.baseline.at(side).at(index);
    }

    return true;
}

bool readCompanies(Reader & reader, Game & game, int side, const PlayerHeader & header, DeploymentTotals & totals)
{
    const Session & session = game.session;
    const bool sparse = (header.quick && ((side == 0) || session.hotseat)) || ((session.force_count != 0) && !header.computer);
    unsigned compact = 0;

    for (unsigned i = 0; i < 4; i++)
    {
        if (sparse)
        {
            if ((session.roster.at(side).mask & binary::bit(i)) == 0U)
            {
                continue;
            }
        }
        else if (i >= header.companies)
        {
            break;
        }

        if (!readCompany(reader, game, side, header.computer, i, compact, totals))
        {
            return false;
        }

        compact++;
    }

    return true;
}

bool validDeployment(const Session & session, int side, const PlayerHeader & header, const DeploymentTotals & totals)
{
    const auto & cards = side != 0 ? session.opponent : session.local;

    if ((totals.detachment == 0) || ((totals.deployed != 0) && (totals.detachment != totals.deployed)) ||
        ((totals.detachment < board::detachmentSlots) && !header.computer && (cards.at(totals.detachment) != nullptr)))
    {
        return false;
    }

    return (header.points >= 0) && (header.points <= totals.points) &&
           ((session.round != 1) || (session.turn != 0) || (header.points == std::max(0, totals.points - totals.lostPoints)));
}

bool readPlayer(Reader & reader, Game & game, int side)
{
    Session & session = game.session;
    const auto header = readPlayerHeader(reader, session, side, playerEdge(&session, side));

    if (!header)
    {
        return false;
    }

    DeploymentTotals totals;

    if (header->computer && (session.force_count != 0))
    {
        // Use deployed strength, not the surviving score. In a counterattack
        // the computer buys first, before the human contributes to the cap.
        const auto & baseline = session.baseline.front();
        const int strength = side != 0 ? std::accumulate(baseline.begin(), baseline.end(), 0) : 0;
        totals.deployed = deploymentCards(&game, &battleRegion(&session)->enemy, strength, totals.indices);

        if (totals.deployed == 0)
        {
            return false;
        }
    }

    if (!readCompanies(reader, game, side, *header, totals) || !validDeployment(session, side, *header, totals))
    {
        return false;
    }

    if (side != 0)
    {
        session.enemy_points = header->points;
    }
    else
    {
        session.points = header->points;
    }

    return !reader.failed;
}

} // namespace

void writePlayers(Writer & writer, const Session & session)
{
    put32(&writer, 2);
    writePlayer(writer, session, 0);
    writePlayer(writer, session, 1);
}

bool readPlayers(Reader & reader, Game & game)
{
    return (dword(&reader) == 2) && readPlayer(reader, game, 0) && readPlayer(reader, game, 1);
}

} // namespace save_io
