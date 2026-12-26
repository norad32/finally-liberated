#include "io/save/player_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/grid.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>

namespace save_io
{

namespace
{

constexpr int defaultPoints = 1000;
constexpr size_t factionField = 6;
constexpr int minimumComputerBudget = 500;

// The same eight words identify the player on disk and validate the
// deployment edge, controller and faction against the staged session.
auto playerIdentity(const MatchState & match, int side, Position edge)
{
    return std::array{0, side, edge.x, edge.y, isHuman(match, side) ? 0 : 2, 0, match.armies.at(side).faction, side};
}

bool isLastHuman(const MatchState & match, int side)
{
    return isHuman(match, side) && std::ranges::none_of(std::span{match.armies}.subspan(side + 1), &Army::human);
}

// Slots one and two always oppose each other. Later armies can join either faction.
bool validFaction(const MatchState & match, int side)
{
    const int faction = match.armies.at(side).faction;
    return ((faction == faction_id::imperial) || (faction == faction_id::ork)) && ((side != 1) || defends(match, side)) &&
           (!isLastHuman(match, side) || (faction == match.side));
}

bool readBudget(Reader & reader, MatchState & match, int side, bool quick)
{
    const int budget = binary::signedDword(&reader);

    if (quick && !isHuman(match, side))
    {
        if ((budget < minimumComputerBudget) || (budget > slot_rules::maxBudget))
        {
            return false;
        }

        match.armies.at(side).budget = budget;
        return true;
    }

    // Quick setup leaves the last human's unspent points in the session.
    // In hotseat each player also retains a separate roster budget.
    if (isHotseat(match))
    {
        if ((static_cast<unsigned>(budget) > slot_rules::maxBudget) || (isLastHuman(match, side) && (budget != match.budget)))
        {
            return false;
        }

        match.armies.at(side).roster.budget = budget;
        return true;
    }

    return budget == (quick ? match.budget : defaultPoints);
}

} // namespace

void writePlayerHeader(Writer & writer, const MatchState & match, int side, Position edge)
{
    const bool quick = (match.flags & match_flag::quickBattle) != 0;
    const Army & army = match.armies.at(side);
    const int remaining = isHotseat(match) ? army.roster.budget : match.budget;
    const int budget = army.human ? remaining : army.budget;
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

std::optional<PlayerHeader> readPlayerHeader(Reader & reader, Session & session, int side)
{
    const bool quick = (session.flags & match_flag::quickBattle) != 0;
    const bool computer = !isHuman(session, side);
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
    decltype(playerIdentity(session, side, {})) identity{};
    std::ranges::generate(identity, [&reader] { return binary::signedDword(&reader); });
    session.armies.at(side).faction = identity.at(factionField);

    if (!validFaction(session, side) || (identity != playerIdentity(session, side, playerEdge(&session, side))))
    {
        return std::nullopt;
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
