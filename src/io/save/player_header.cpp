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

constexpr int defaultResourcePoints = 1000;
constexpr int computer = 2;
constexpr int minimumComputerResourcePoints = 500;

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

// Quick Battle setup leaves the last human's unspent resource points in the session.
// In hot-seat play each human's roster also keeps its own total.
void restoreResourcePoints(LoadLog & log, Session & session, int armyIndex, bool quickBattle, int resourcePoints)
{
    Army & army = session.armies.at(armyIndex);
    int used = quickBattle ? session.resourcePoints : defaultResourcePoints;

    if (quickBattle && !isHuman(session, armyIndex))
    {
        used = army.resourcePoints = std::clamp(resourcePoints, minimumComputerResourcePoints, slot_rules::maxResourcePoints);
    }
    else if (isHotseat(session))
    {
        used = isLastHuman(session, armyIndex) ? session.resourcePoints
                                               : std::clamp(resourcePoints, 0, slot_rules::maxResourcePoints);
        army.roster.resourcePoints = used;
    }

    log.replace("resource points", resourcePoints, used);
}

} // namespace

battle_file::PlayerRecord capturePlayerHeader(const Session & session, int armyIndex, Position edge)
{
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const Army & army = session.armies.at(armyIndex);
    int resourcePoints = defaultResourcePoints;

    if (quickBattle)
    {
        const int remaining = isHotseat(session) ? army.roster.resourcePoints : session.resourcePoints;
        resourcePoints = army.human ? remaining : army.resourcePoints;
    }

    battle_file::PlayerRecord record;
    record.companies = army.companies;
    record.armyIndex = record.secondArmyIndex = armyIndex;
    record.edgeX = edge.x;
    record.edgeY = edge.y;
    record.controller = isHuman(session, armyIndex) ? 0 : computer;
    record.armyType = army.armyType;
    record.resourcePoints = resourcePoints;
    record.map = quickBattle ? session.scenario : slot_rules::defaultMap;
    record.moraleScore = army.moraleScore;
    record.armyLeader = army.armyLeader;
    return record;
}

std::optional<PlayerHeader>
restorePlayerHeader(LoadLog & log, const battle_file::PlayerRecord & record, Session & session, int armyIndex)
{
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const bool computerControlled = !isHuman(session, armyIndex);
    Army & army = session.armies.at(armyIndex);
    unsigned expected = quickBattle || (session.campaignRegimentCount != 0) ? static_cast<unsigned>(army.companies) : 1;

    if (computerControlled)
    {
        expected = quickBattle ? record.companies : battleRegion(session)->enemy.companies;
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
        !log.expect("controller", record.controller, computerControlled ? computer : 0))
    {
        return std::nullopt;
    }

    if (const Position edge = armyEdge(session, armyIndex); (record.edgeX != edge.x) || (record.edgeY != edge.y))
    {
        log.repair("edge {}, {} instead of {}, {}", record.edgeX, record.edgeY, edge.x, edge.y);
    }

    log.replace("second army number", record.secondArmyIndex, armyIndex);
    log.replace("scenario", record.map, quickBattle ? session.scenario : slot_rules::defaultMap);
    restoreResourcePoints(log, session, armyIndex, quickBattle, record.resourcePoints);

    // Saved names can contain nonzero bytes after the terminator.
    army.armyLeader = record.armyLeader;

    if (!std::ranges::contains(army.armyLeader, '\0'))
    {
        log.repair("the army leader's name has no end");
        army.armyLeader.back() = '\0';
    }

    return PlayerHeader{
        .companies = record.companies,
        .moraleScore = record.moraleScore,
        .quickBattle = quickBattle,
        .computerControlled = computerControlled,
    };
}

} // namespace save_io
