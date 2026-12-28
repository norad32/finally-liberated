#include "io/save/player_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/grid.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <span>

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

// Quick setup leaves the last human's unspent points in the session.
// In hotseat each player also retains a separate roster budget.
void restoreBudget(LoadLog & log, Session & session, int side, bool quick, int budget)
{
    Army & army = session.armies.at(side);
    int used = quick ? session.budget : defaultPoints;

    if (quick && !isHuman(session, side))
    {
        used = army.budget = std::clamp(budget, minimumAiBudget, slot_rules::maxBudget);
    }
    else if (isHotseat(session))
    {
        used = isLastHuman(session, side) ? session.budget : std::clamp(budget, 0, slot_rules::maxBudget);
        army.roster.budget = used;
    }

    log.replace("budget", budget, used);
}

} // namespace

battle_file::PlayerRecord capturePlayerHeader(const Session & session, int side, Position edge)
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
    return record;
}

std::optional<PlayerHeader>
restorePlayerHeader(LoadLog & log, const battle_file::PlayerRecord & record, Session & session, int side)
{
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const bool ai = !isHuman(session, side);
    Army & army = session.armies.at(side);
    unsigned expected = quick || (session.forceCount != 0) ? static_cast<unsigned>(army.companies) : 1;

    if (ai)
    {
        expected = quick ? record.companies : battleRegion(session)->enemy.companies;
    }

    if (!log.inRange("companies", record.companies, 1, 4) || !log.expect("companies", record.companies, expected))
    {
        return std::nullopt;
    }

    army.companies = static_cast<int>(record.companies);
    army.faction = record.faction;

    if (!validFaction(session, side))
    {
        log.reject(LoadFailure::Damaged, "faction {}", record.faction);
        return std::nullopt;
    }

    if (!log.expect("army number", record.side, side) || !log.expect("controller", record.controller, ai ? computer : 0))
    {
        return std::nullopt;
    }

    // The region decides where an army stands.
    if (const Position edge = armyEdge(session, side); (record.edgeX != edge.x) || (record.edgeY != edge.y))
    {
        log.repair("edge {}, {} instead of {}, {}", record.edgeX, record.edgeY, edge.x, edge.y);
    }

    log.replace("second army number", record.side2, side);
    log.replace("scenario", record.map, quick ? session.scenario : slot_rules::defaultMap);
    restoreBudget(log, session, side, quick, record.budget);

    // Win32 saves can contain nonzero bytes after the terminator.
    army.commander = record.commander;

    if (!std::ranges::contains(army.commander, '\0'))
    {
        log.repair("the commander's name has no end");
        army.commander.back() = '\0';
    }

    return PlayerHeader{.companies = record.companies, .points = record.points, .quick = quick, .ai = ai};
}

} // namespace save_io
