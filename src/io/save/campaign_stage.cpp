#include "io/save/campaign_stage.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <utility>

namespace save_io
{

namespace
{

constexpr int lastDefenseStage = 17;
constexpr int reinforcedDefense = 0x50;

int offensiveTurn(const char * map)
{
    for (size_t i = 1; i < offensive.size(); i++)
    {
        if (strcmp(map, offensive.at(i).map) == 0)
        {
            return static_cast<int>(i);
        }
    }

    return 0;
}

bool restoreProgress(Session & session, const header_file::CampaignRecord & record)
{
    if ((record.strength != slot_rules::initialStrength) ||
        std::ranges::any_of(record.unlocks, [](uint8_t unlocked) { return unlocked > 1; }))
    {
        return false;
    }

    session.scenes_seen = record.scenesSeen;
    session.scenes_requested = record.scenesRequested;
    session.unlocks = record.unlocks;
    session.targets = record.targets;
    session.stage = record.stage;
    session.substep = record.substep;
    return true;
}

bool checkCounterStage(const Session & session, bool defended)
{
    return (session.stage == slot_rules::targetStage) && (session.substep == 1) &&
           (session.targets.front() == (defended ? 0 : slot_rules::frontier)) && (session.targets.at(1) == 1) &&
           (session.targets.at(2) == 1);
}

bool checkDefenseStage(const Session & session, bool defended, bool siege)
{
    const bool validStage =
        defended ? (session.stage >= slot_rules::defenseStage) && (session.stage <= lastDefenseStage)
                 : (session.stage == slot_rules::targetStage) || (siege && (session.stage == slot_rules::defenseStage));
    return validStage && (session.substep == 0U) && (session.targets.front() == (defended ? 0 : slot_rules::frontier)) &&
           (session.targets.at(1) == 1) && (session.targets.at(2) == 1) && ((session.scenes_seen & 2U) != 0U);
}

bool identifyCampaign(const Session & session, unsigned scenario, const char * map, CampaignLoad & load)
{
    load.counter = (session.flags & session_flag::defense) != 0;
    load.defended = ((session.flags == 0) || (session.flags == slot_rules::reinforcedDefenseSave)) &&
                    (scenario == slot_rules::defenseScenario) && (strcmp(map, "INTRO1.MPP") == 0);
    load.march = ((session.flags & ~session_flag::tacticalSave) == 0) && (session.stage == 0U) && (session.budget == 0) &&
                 (session.scenes_seen == 3) && (session.scenes_requested == 0U) && (session.substep == UINT8_MAX);
    load.captured = !load.march && !load.defended && ((session.flags & slot_rules::reinforcedFlag) == 0);
    load.reserve = ((session.flags == 0) || (session.flags == slot_rules::defenseSave)) &&
                   (scenario == slot_rules::defenseScenario) && (strcmp(map, "CITY_A1A.MPP") == 0);

    if (load.counter && !load.defended && !load.reserve)
    {
        return false;
    }

    load.siege = !load.march && ((session.flags & ~session_flag::tacticalSave) == 0) && (scenario == slot_rules::defaultMap) &&
                 (strcmp(map, "ORKHULK1.MPP") == 0);

    return true;
}

bool identifyOffensive(const Session & session, unsigned scenario, const char * map, CampaignLoad & load)
{
    // The stage identifies prior conquests; the tactical header identifies
    // the target. Stavok and Saratov, for example, both use FARM01.MPP.
    load.attacking = (session.flags == session_flag::tacticalSave) && !load.march && !load.siege;

    if (load.attacking && ((session.stage < 1) || (session.stage > slot_rules::lastOffensiveStage)))
    {
        return false;
    }

    load.fieldTurn = load.attacking ? session.stage : 0;

    if (!load.attacking && load.captured && !load.siege)
    {
        load.fieldTurn = offensiveTurn(map);
    }

    /* The first victory at the fortress removes its mobile guard. The
       regiment and the last conquered region are still at Konovof. */
    load.capturedTurn = load.siege ? offensiveTurn("CITY_A1A.MPP") : load.fieldTurn - static_cast<int>(load.attacking);
    load.fightingGuard = load.siege && load.tactical && (session.stage == slot_rules::targetStage);
    load.regional = load.siege || (load.fieldTurn != 0);

    if (load.regional && !load.attacking && !load.reserve && !load.siege &&
        (scenario != (offensive.at(load.fieldTurn).region == slot_rules::frontier
                          ? static_cast<unsigned>(slot_rules::frontierScenario)
                          : static_cast<unsigned>(slot_rules::defaultMap))))
    {
        return false;
    }

    load.arid = load.capturedTurn == 1;

    return true;
}

bool checkCampaignStage(const Session & session, unsigned scenario, const CampaignLoad & load)
{
    if ((session.difficulty != slot_rules::campaignDifficulty) || (session.side != faction_id::imperial) ||
        (session.budget < 0))
    {
        return false;
    }

    if (load.counter)
    {
        return checkCounterStage(session, load.defended);
    }

    if (load.defended || load.reserve || load.siege)
    {
        return checkDefenseStage(session, load.defended, load.siege);
    }

    if (load.regional)
    {
        if (std::cmp_less(session.stage, load.capturedTurn) || (session.stage > load.capturedTurn + 1))
        {
            return false;
        }
    }
    else if (!(load.march && load.tactical))
    {
        const bool extended = (session.flags == slot_rules::reinforced) || (load.captured && !load.tactical);
        if ((scenario != slot_rules::frontierScenario) || (session.stage > (extended ? slot_rules::lastOffensiveStage : 1)))
        {
            return false;
        }
    }

    return session.substep == UINT8_MAX;
}

bool restoreOutcome(const header_file::CampaignRecord & record, CampaignLoad & load)
{
    load.victory = record.victory;
    load.noLeader = record.noLeader;

    if ((load.victory > 1) || (load.noLeader > 1) || (record.unused != 0U) || (load.attacking && (load.victory == 0U)))
    {
        return false;
    }

    if (load.arid)
    {
        return load.noLeader == load.victory;
    }

    const bool missingLeader = (load.capturedTurn == slot_rules::firstReinforcement) || (load.siege && !load.fightingGuard);
    return (load.victory != 0U) && (load.noLeader == static_cast<unsigned>(missingLeader));
}

} // namespace

bool readCampaignStage(Session & session, unsigned scenario, CampaignLoad & load)
{
    load.scenario = scenario;
    load.tactical = (session.flags & session_flag::tacticalSave) != 0;
    Reader saved = session.saved_session;
    const auto record = decode<header_file::CampaignRecord>(saved);

    if (!record || !restoreProgress(session, *record))
    {
        return false;
    }

    load.path = savedPath(session.saved_session);
    const std::string_view path{load.path.data()};

    if (!path.starts_with("mpp\\") || (path.size() == game_limits::campaignPathBytes))
    {
        return false;
    }

    /* CITY_A1A and the opening maps share scenario 811. Identify the
       offensive by its saved filename, then check the region's scenario. */
    const char * map = path.substr(4).data();

    return identifyCampaign(session, scenario, map, load) && identifyOffensive(session, scenario, map, load) &&
           checkCampaignStage(session, scenario, load) && restoreOutcome(*record, load);
}

bool isRegionalBattle(const Session & session)
{
    if (session.difficulty != slot_rules::campaignDifficulty)
    {
        return false;
    }

    const auto flags = session.flags & ~session_flag::tacticalSave;

    if (flags == slot_rules::reinforced)
    {
        return (session.enemyRegion == 1) && (session.stage <= 1) && (session.armies.front().companies > 0) &&
               (strcmp(battleRegion(session)->map.data(), "STARPORT.MPP") == 0);
    }

    if (flags != 0U)
    {
        const bool home = (flags == reinforcedDefense) && (session.enemyRegion == 0);
        const bool frontier = (flags == session_flag::defense) && (session.enemyRegion == slot_rules::frontier) &&
                              (session.forceCount == 3) && (session.force_index == 1);
        return (session.stage == slot_rules::targetStage) && (session.viewer == 1) && (home || frontier) &&
               (session.scenario == slot_rules::defenseScenario) && (battleRegion(session)->mobile.p != nullptr);
    }

    if (session.stage == 0U)
    {
        return (session.forceCount == 1) && (session.scenes_seen == 3) && (session.armies.front().companies > 0);
    }

    if (session.stage <= slot_rules::lastOffensiveStage)
    {
        const int count = session.stage >= slot_rules::firstReinforcement ? 3 : 2;
        return (session.forceCount == count) && (session.forces.at(session.force_index).actions == 0) &&
               (battleRegion(session)->retainedCount == 1);
    }

    // The mobile guard is fought first, the fortress garrison one stage later.
    const bool guard = session.regions.at(board::fortress).mobile.p != nullptr;
    return (session.forceCount == 3) && (session.force_index == 1) && (session.enemyRegion == board::fortress) &&
           std::cmp_equal(session.stage, guard ? slot_rules::targetStage : slot_rules::defenseStage);
}

} // namespace save_io
