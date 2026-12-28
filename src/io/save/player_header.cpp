#include "io/save/player_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/grid.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

constexpr int defaultPoints = 1000;
constexpr int computer = 2;
constexpr int minimumAiBudget = 500;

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

bool restoreBudget(Session & session, int side, bool quick, int budget)
{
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
    int budget = defaultPoints;

    if (quick)
    {
        const int remaining = isHotseat(session) ? army.roster.budget : session.budget;
        budget = army.human ? remaining : army.budget;
    }

    battle_file::PlayerRecord record;
    record.companies = army.companies;
    record.side = record.side2 = side;
    record.edgeX = edge.x;
    record.edgeY = edge.y;
    record.controller = isHuman(session, side) ? 0 : computer;
    record.faction = army.faction;
    record.budget = budget;
    record.map = quick ? session.scenario : slot_rules::defaultMap;
    record.points = army.points;
    record.commander = army.commander;
    write(writer, record);
}

std::optional<PlayerHeader> readPlayerHeader(SaveReader & reader, Session & session, int side)
{
    const auto record = decode<battle_file::PlayerRecord>(reader);

    if (!record)
    {
        return std::nullopt;
    }

    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const bool ai = !isHuman(session, side);
    Army & army = session.armies.at(side);
    unsigned expected = quick || (session.forceCount != 0) ? static_cast<unsigned>(army.companies) : 1;

    if (ai)
    {
        expected = quick ? record->companies : battleRegion(session)->enemy.companies;
    }

    if ((record->companies == 0U) || (record->companies > 4) || (record->companies != expected))
    {
        return std::nullopt;
    }

    army.companies = static_cast<int>(record->companies);
    army.faction = record->faction;
    const Position edge = armyEdge(session, side);

    if (!validFaction(session, side) || (record->unused != 0) || (record->unused2 != 0) || (record->side != side) ||
        (record->side2 != side) || (record->edgeX != edge.x) || (record->edgeY != edge.y) ||
        (record->controller != (ai ? computer : 0)))
    {
        return std::nullopt;
    }

    if (!restoreBudget(session, side, quick, record->budget) ||
        std::cmp_not_equal(record->map, quick ? session.scenario : slot_rules::defaultMap) ||
        !std::ranges::contains(record->commander, '\0'))
    {
        return std::nullopt;
    }

    // Win32 saves can contain nonzero bytes after the terminator.
    army.commander = record->commander;
    return PlayerHeader{.companies = record->companies, .points = record->points, .quick = quick, .ai = ai};
}

} // namespace save_io
