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

bool isLastHuman(const Session & session, int armyIndex)
{
    return isHuman(session, armyIndex) && std::ranges::none_of(std::span{session.armies}.subspan(armyIndex + 1), &Army::human);
}

bool validArmyType(const Session & session, int armyIndex)
{
    const int armyType = session.armies.at(armyIndex).armyType;
    return ((armyType == army_type::imperial) || (armyType == army_type::ork)) &&
           ((armyIndex != 1) || defends(session, armyIndex)) &&
           (!isLastHuman(session, armyIndex) || (armyType == session.armyType));
}

// Quick setup leaves the last human's unspent points in the session.
// In hotseat each player also retains a separate roster budget.
void restoreBudget(LoadLog & log, Session & session, int armyIndex, bool quick, int budget)
{
    Army & army = session.armies.at(armyIndex);
    int used = quick ? session.budget : defaultPoints;

    if (quick && !isHuman(session, armyIndex))
    {
        used = army.budget = std::clamp(budget, minimumAiBudget, slot_rules::maxBudget);
    }
    else if (isHotseat(session))
    {
        used = isLastHuman(session, armyIndex) ? session.budget : std::clamp(budget, 0, slot_rules::maxBudget);
        army.roster.budget = used;
    }

    log.replace("budget", budget, used);
}

} // namespace

battle_file::PlayerRecord capturePlayerHeader(const Session & session, int armyIndex, Position edge)
{
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const Army & army = session.armies.at(armyIndex);
    int budget = defaultPoints;

    if (quick)
    {
        const int remaining = isHotseat(session) ? army.roster.budget : session.budget;
        budget = army.human ? remaining : army.budget;
    }

    battle_file::PlayerRecord record;
    record.companies = army.companies;
    record.armyIndex = record.secondArmyIndex = armyIndex;
    record.edgeX = edge.x;
    record.edgeY = edge.y;
    record.controller = isHuman(session, armyIndex) ? 0 : computer;
    record.armyType = army.armyType;
    record.budget = budget;
    record.map = quick ? session.scenario : slot_rules::defaultMap;
    record.points = army.points;
    record.armyLeader = army.armyLeader;
    return record;
}

std::optional<PlayerHeader>
restorePlayerHeader(LoadLog & log, const battle_file::PlayerRecord & record, Session & session, int armyIndex)
{
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const bool ai = !isHuman(session, armyIndex);
    Army & army = session.armies.at(armyIndex);
    unsigned expected = quick || (session.campaignRegimentCount != 0) ? static_cast<unsigned>(army.companies) : 1;

    if (ai)
    {
        expected = quick ? record.companies : battleRegion(session)->enemy.companies;
    }

    if (!log.inRange("companies", record.companies, 1, 4) || !log.expect("companies", record.companies, expected))
    {
        return std::nullopt;
    }

    army.companies = static_cast<int>(record.companies);
    army.armyType = record.armyType;

    if (!validArmyType(session, armyIndex))
    {
        log.reject(LoadFailure::Damaged, "army type {}", record.armyType);
        return std::nullopt;
    }

    if (!log.expect("army number", record.armyIndex, armyIndex) ||
        !log.expect("controller", record.controller, ai ? computer : 0))
    {
        return std::nullopt;
    }

    if (const Position edge = armyEdge(session, armyIndex); (record.edgeX != edge.x) || (record.edgeY != edge.y))
    {
        log.repair("edge {}, {} instead of {}, {}", record.edgeX, record.edgeY, edge.x, edge.y);
    }

    log.replace("second army number", record.secondArmyIndex, armyIndex);
    log.replace("scenario", record.map, quick ? session.scenario : slot_rules::defaultMap);
    restoreBudget(log, session, armyIndex, quick, record.budget);

    // Win32 saves can contain nonzero bytes after the terminator.
    army.armyLeader = record.armyLeader;

    if (!std::ranges::contains(army.armyLeader, '\0'))
    {
        log.repair("the army leader's name has no end");
        army.armyLeader.back() = '\0';
    }

    return PlayerHeader{.companies = record.companies, .points = record.points, .quick = quick, .ai = ai};
}

} // namespace save_io
