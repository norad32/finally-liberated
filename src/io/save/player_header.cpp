#include "io/save/player_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/grid.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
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
constexpr int minimumAiBudget = 500;

// The same eight words identify the player on disk and validate the
// deployment edge, controller and faction against the staged session.
auto playerIdentity(const Session & session, int side, Position edge)
{
    return std::array{0, side, edge.x, edge.y, isHuman(session, side) ? 0 : 2, 0, session.armies.at(side).faction, side};
}

bool isLastHuman(const Session & session, int side)
{
    return isHuman(session, side) && std::ranges::none_of(std::span{session.armies}.subspan(side + 1), &Army::human);
}

// Slots one and two always oppose each other. Later armies can join either faction.
bool validFaction(const Session & session, int side)
{
    const int faction = session.armies.at(side).faction;
    return ((faction == faction_id::imperial) || (faction == faction_id::ork)) && ((side != 1) || defends(session, side)) &&
           (!isLastHuman(session, side) || (faction == session.side));
}

bool readBudget(SaveReader & reader, Session & session, int side, bool quick)
{
    const int budget = binary::signedDword(&reader);

    if (quick && !isHuman(session, side))
    {
        if ((budget < minimumAiBudget) || (budget > slot_rules::maxBudget))
        {
            return false;
        }

        session.armies.at(side).budget = budget;
        return true;
    }

    // Quick setup leaves the last human's unspent points in the session.
    // In hotseat each player also retains a separate roster budget.
    if (isHotseat(session))
    {
        if ((static_cast<unsigned>(budget) > slot_rules::maxBudget) ||
            (isLastHuman(session, side) && (budget != session.budget)))
        {
            return false;
        }

        session.armies.at(side).roster.budget = budget;
        return true;
    }

    return budget == (quick ? session.budget : defaultPoints);
}

} // namespace

void writePlayerHeader(Writer & writer, const Session & session, int side, Position edge)
{
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const Army & army = session.armies.at(side);
    const int remaining = isHotseat(session) ? army.roster.budget : session.budget;
    const int budget = army.human ? remaining : army.budget;
    put32(&writer, session.armies.at(side).companies);

    for (const int value : playerIdentity(session, side, edge))
    {
        put32(&writer, value);
    }

    put32(&writer, quick ? budget : defaultPoints);
    put32(&writer, quick ? session.scenario : slot_rules::defaultMap);
    put32(&writer, session.armies.at(side).points);
    append(&writer, session.armies.at(side).commander.data(), game_limits::commanderBytes);
}

std::optional<PlayerHeader> readPlayerHeader(SaveReader & reader, Session & session, int side)
{
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const bool ai = !isHuman(session, side);
    const unsigned companies = dword(&reader);
    unsigned expected = quick || (session.forceCount != 0) ? static_cast<unsigned>(session.armies.at(side).companies) : 1;

    if (ai)
    {
        expected = quick ? companies : battleRegion(session)->enemy.companies;
    }

    if ((companies == 0U) || (companies > 4) || (companies != expected))
    {
        return std::nullopt;
    }

    session.armies.at(side).companies = static_cast<int>(companies);
    decltype(playerIdentity(session, side, {})) identity{};
    std::ranges::generate(identity, [&reader] { return binary::signedDword(&reader); });
    session.armies.at(side).faction = identity.at(factionField);

    if (!validFaction(session, side) || (identity != playerIdentity(session, side, armyEdge(session, side))))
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
    return PlayerHeader{.companies = companies, .points = points, .quick = quick, .ai = ai};
}

} // namespace save_io
