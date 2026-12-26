#include "io/save/player_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/grid.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>

namespace save_io
{

namespace
{

constexpr int defaultPoints = 1000;
constexpr int minimumComputerBudget = 500;

bool isComputer(const MatchState & match, int side)
{
    return !isHuman(match, side);
}

// The same eight words identify the player on disk and validate the
// deployment edge, controller and faction against the staged session.
auto playerIdentity(const MatchState & match, int side, Position edge)
{
    return std::array{0, side, edge.x, edge.y, isComputer(match, side) ? 2 : 0, 0, match.armies.at(side).faction, side};
}

bool readBudget(Reader & reader, MatchState & match, int side, bool quick)
{
    const int budget = binary::signedDword(&reader);

    // Quick setup leaves the last human's unspent points in the session.
    // In hotseat each player also retains a separate roster budget.
    if (match.hotseat)
    {
        if ((static_cast<unsigned>(budget) > slot_rules::maxBudget) || ((side != 0) && (budget != match.budget)))
        {
            return false;
        }

        match.armies.at(side).roster.budget = budget;
        return true;
    }

    if (quick && isComputer(match, side))
    {
        if ((budget < minimumComputerBudget) || (budget > slot_rules::maxBudget))
        {
            return false;
        }

        match.enemy_budget = budget;
        return true;
    }

    return budget == (quick ? match.budget : defaultPoints);
}

} // namespace

void writePlayerHeader(Writer & writer, const MatchState & match, int side, Position edge)
{
    const bool quick = (match.flags & match_flag::quickBattle) != 0;
    const int singleBudget = isComputer(match, side) ? match.enemy_budget : match.budget;
    const int budget = match.hotseat ? match.armies.at(side).roster.budget : singleBudget;
    put32(&writer, match.armies.at(side).companies);

    for (const int value : playerIdentity(match, side, edge))
    {
        put32(&writer, value);
    }

    put32(&writer, quick ? budget : defaultPoints);
    put32(&writer, quick ? match.scenario : slot_rules::defaultMap);
    put32(&writer, match.armies.at(side).points);
    append(&writer, match.armies.at(side).commander.data(), game_limits::commanderBytes);
}

std::optional<PlayerHeader> readPlayerHeader(Reader & reader, Session & session, int side, Position edge)
{
    const bool quick = (session.flags & match_flag::quickBattle) != 0;
    const bool computer = isComputer(session, side);
    const unsigned companies = dword(&reader);
    unsigned expected = quick || (session.force_count != 0) ? static_cast<unsigned>(session.armies.at(side).companies) : 1;

    if (computer)
    {
        expected = quick ? companies : battleRegion(&session)->enemy.companies;
    }

    if ((companies == 0U) || (companies > 4) || (companies != expected))
    {
        return std::nullopt;
    }

    session.armies.at(side).companies = static_cast<int>(companies);
    const int lastHuman = session.hotseat ? 1 : session.owner;
    session.armies.at(side).faction = side == lastHuman ? session.side : slot_rules::factionSum - session.side;

    for (const int value : playerIdentity(session, side, edge))
    {
        if (dword(&reader) != static_cast<unsigned>(value))
        {
            return std::nullopt;
        }
    }

    if (!readBudget(reader, session, side, quick) ||
        (dword(&reader) != static_cast<unsigned>(quick ? session.scenario : slot_rules::defaultMap)))
    {
        return std::nullopt;
    }

    const int points = binary::signedDword(&reader);
    const uint8_t * name = take(&reader, game_limits::commanderBytes);

    if ((name == nullptr) || (memchr(name, 0, game_limits::commanderBytes) == nullptr))
    {
        return std::nullopt;
    }

    // Win32 saves can contain nonzero bytes after the terminator.
    memcpy(session.armies.at(side).commander.data(), name, game_limits::commanderBytes);
    return PlayerHeader{.companies = companies, .points = points, .quick = quick, .computer = computer};
}

} // namespace save_io
