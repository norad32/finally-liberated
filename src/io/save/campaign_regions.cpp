#include "io/save/campaign_regions.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/session.hpp"
#include "io/save/campaign_stage.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <utility>

namespace save_io
{

namespace
{

namespace reg = regiment_record;

constexpr int firstRegional = 0x2100;
constexpr int stackedRegion = 0x82;
constexpr int strategicMapWidth = 1226;
constexpr int strategicMapHeight = 714;
constexpr int mapExtent = 128;
constexpr int reserveRegion = 37;
constexpr int mobileGuard = 0x30;
constexpr int mobileAttack = 0x10;

constexpr size_t scenarioOffset = 89;
constexpr size_t afterScenario = scenarioOffset + sizeof(uint16_t);
constexpr int regionVersion = 0x410;

/* Both regiments of a stacked region survive in the file regardless of which is selected.
   They must share the deployment grid. */
bool splitMobile(Session & session, const Catalog & catalog, int index, int kind)
{
    Region * region = &session.regions.at(index);
    Reader raw = region->retained;
    Regiment resident = {};
    Regiment mobile = {};

    if ((region->retainedCount != stackedRegion) || !readRegiment(&raw, &resident, &catalog) || (raw.left < reg::bytes) ||
        std::cmp_not_equal(storage::at(region->retained.remaining(), reg::region), index) ||
        (storage::at(region->retained.remaining(), reg::actions) != 1) ||
        std::cmp_not_equal(storage::at(raw.remaining(), reg::region), index) ||
        std::cmp_not_equal(storage::at(raw.remaining(), reg::actions), kind) ||
        (memcmp(region->retained.remaining().subspan(reg::grid).data(),
                raw.remaining().subspan(reg::grid).data(),
                reg::gridBytes) != 0))
    {
        return false;
    }

    region->retained.left -= raw.left;
    region->mobile = raw;
    region->mobileKind = kind;

    if (!readRegiment(&raw, &mobile, &catalog) || (raw.left != 0U) || (mobile.detachmentCount == 0))
    {
        return false;
    }

    region->mobileCardKey = mobile.keys.at(mobile.detachmentCount - 1);
    region->enemy = resident;
    return true;
}

bool checkCapturedRegions(const Session & session, const CampaignLoad & load)
{
    for (int i = 1; (load.victory != 0U) && (i <= load.capturedTurn); i++)
    {
        const Region * held = &session.regions.at(offensive.at(i).region);
        const unsigned scene = offensive.at(i).scene;

        if ((held->enemy.companies != 0U) || (held->retained.left != reg::bytes) ||
            (strcmp(held->map.data(), offensive.at(i).map) != 0) || (held->garrison.p != nullptr) ||
            ((scene != 0U) && (((session.scenes_seen & scene) == 0U) || ((session.scenes_requested & scene) == 0U))))
        {
            return false;
        }
    }

    if ((load.tactical || load.captured) &&
        ((strcmp(session.regions.at(1).map.data(), "STARPORT.MPP") != 0) ||
         (session.regions.at(1).scenario != slot_rules::frontierScenario) || (session.regions.front().neighbors.front() != 1)))
    {
        return false;
    }

    if (load.captured && ((session.regions.at(1).enemy.companies != 0U) || (session.regions.at(1).garrison.p != nullptr) ||
                          (session.regions.at(1).retained.left != reg::bytes) || ((session.scenes_seen & 2U) == 0U)))
    {
        return false;
    }

    if (std::cmp_not_equal(session.regions.front().scenario,
                           load.defended ? slot_rules::defenseScenario : slot_rules::frontierScenario) ||
        (strcmp(session.regions.front().map.data(), "INTRO1.MPP") != 0) || (session.regions.front().enemy.companies != 0U) ||
        ((session.scenes_seen & 1U) == 0U) || (session.regions.front().retained.left != reg::bytes))
    {
        return false;
    }

    return true;
}

bool checkRegionNames(const Session & session)
{
    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region * item = &session.regions.at(i);

        if (((i < slot_rules::regionLimit) && ((static_cast<unsigned>(item->x) >= strategicMapWidth) ||
                                               (static_cast<unsigned>(item->y) >= strategicMapHeight))) ||
            (item->stacked != (binary::masked(item->retainedCount, reg::stacked) != 0)) ||
            (item->enemies != binary::masked(item->retainedCount, reg::countMask)) ||
            (strpbrk(item->map.data(), "/\\:") != nullptr) || (strstr(item->map.data(), "..") != nullptr))
        {
            return false;
        }

        for (unsigned j = 0; j < item->objectiveCount; j++)
        {
            if ((item->objectives.at(j).front() >= mapExtent) || (item->objectives.at(j).at(1) >= mapExtent))
            {
                return false;
            }
        }

        for (int j = 0; j < board::directions; j++)
        {
            if ((session.regions.at(i).neighbors.at(j) < -1) ||
                (session.regions.at(i).neighbors.at(j) >= map_limits::regionCount))
            {
                return false;
            }
        }
    }

    return true;
}

bool restoreGarrisons(Session & session, const Catalog & catalog, const CampaignLoad & load)
{
    if ((session.regions.at(slot_rules::regionLimit).enemies != 0U) ||
        (session.regions.at(reserveRegion).retainedCount != static_cast<int>(load.counter)) ||
        (load.counter && (session.regions.at(reserveRegion).enemy.detachmentCount == 0)))
    {
        return false;
    }

    if (!load.defended && ((session.regions.at(slot_rules::frontier).scenario != slot_rules::defenseScenario) ||
                           (strcmp(session.regions.at(board::fortress).map.data(), "ORKHULK1.MPP") != 0) ||
                           (session.regions.at(board::fortress).enemy.detachmentCount == 0)))
    {
        return false;
    }

    /* After defending Zhukov the second reserve leaves the fortress
       and makes one hop toward the regiment per income turn. */
    const int garrison = load.defended || load.reserve || load.fightingGuard ? board::fortress : -1;
    int stacked = load.counter ? session.enemyRegion : garrison;

    if (load.defended && !load.counter)
    {
        for (int turn = slot_rules::defenseStage; std::cmp_less_equal(turn, session.stage); turn++)
        {
            stacked = regionHop(&session, stacked, session.targets.front());

            if ((stacked < 0) || (stacked >= slot_rules::regionLimit))
            {
                return false;
            }
        }
    }

    for (int i = 0; i < slot_rules::regionLimit; i++)
    {
        const Region * region = &session.regions.at(i);

        if (region->retainedCount != (i == stacked ? stackedRegion : 1))
        {
            return false;
        }

        if (region->stacked && !load.counter && !splitMobile(session, catalog, i, mobileGuard))
        {
            return false;
        }
    }

    return true;
}

bool restoreEnemyForce(const Catalog & catalog, const CampaignLoad & load, Region * last)
{
    if (load.fightingGuard || load.counter)
    {
        /* The resident stream must survive the mobile battle for settlement. */
        Reader raw = last->mobile;

        if ((load.fightingGuard && (last->enemy.detachmentCount == 0)) || !readRegiment(&raw, &last->enemy, &catalog) ||
            (raw.left != 0U))
        {
            return false;
        }
    }

    return true;
}

bool transferredGarrison(const Session & session, const Region & region)
{
    for (int i = 0; (region.garrison.p != nullptr) && (i < session.forceCount); i++)
    {
        if (session.forces.at(i).source.p == region.garrison.p)
        {
            return true;
        }
    }

    return false;
}

void writeRegionPrefix(Writer & writer, const Session & session, const Region & region)
{
    const auto & prefix = region.prefix;
    if (transferredGarrison(session, region))
    {
        // The transferred regiment now appears in the player's force list.
        const size_t start = static_cast<size_t>(region.garrison.p - prefix.p);
        const size_t end = start + region.garrison.left;
        append(&writer, prefix.p, start - 1);
        put8(&writer, 0);
        append(&writer, prefix.remaining().subspan(end).data(), prefix.left - end);
    }
    else if ((region.scenario >= firstRegional) && (prefix.left >= afterScenario))
    {
        append(&writer, prefix.p, scenarioOffset);
        put16(&writer, region.scenario);
        append(&writer, prefix.remaining().subspan(afterScenario).data(), prefix.left - afterScenario);
    }
    else
    {
        section(&writer, prefix);
    }
}

void writeResident(Writer & writer, const Region & region)
{
    put8(&writer, region.retainedCount);

    if (!region.residentDefeated)
    {
        section(&writer, region.retained);
        return;
    }

    // A defeated regiment keeps its deployment grid but loses its companies.
    const auto record = region.retained.remaining();
    append(&writer, record.data(), reg::count);
    put8(&writer, 0);
    append(&writer, record.subspan(reg::count + 1).data(), reg::presence - reg::count - 1);
    put8(&writer, 0);
    append(&writer, record.subspan(reg::presence + 1).data(), reg::bytes - reg::presence - 1);
}

} // namespace

void writeCampaignRegions(Writer & writer, const Session & session)
{
    put32(&writer, regionVersion);

    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region & region = session.regions.at(i);
        writeRegionPrefix(writer, session, region);
        writeResident(writer, region);

        if (region.mobile.p != nullptr)
        {
            if ((region.mobile.left < reg::bytes) || (region.retained.left < reg::bytes))
            {
                writer.failed = true;
                return;
            }

            append(&writer, region.mobile.p, reg::region);
            put8(&writer, i);
            put8(&writer, region.mobileKind);
            append(&writer, region.retained.remaining().subspan(reg::grid).data(), reg::gridBytes);
            append(&writer, region.mobile.remaining().subspan(reg::bytes).data(), region.mobile.left - reg::bytes);
        }

        section(&writer, region.suffix);
    }
}

bool readCampaignRegions(SaveReader & reader,
                         Session & session,
                         Random & rng,
                         const Catalog & catalog,
                         const CampaignLoad & load)
{
    // Reading the regions draws the enemy choices. Commit the outcome only
    // once that stream has been decoded, before restoring mobile forces.
    if (!readRegions(&reader, session.regions, &rng, &catalog))
    {
        return false;
    }

    session.regionCount = map_limits::regionCount;
    session.scenario = static_cast<int>(load.scenario);
    session.victory = load.victory != 0U;
    session.no_leader = load.noLeader != 0U;
    const auto map = std::string_view{load.path.data()}.substr(4);

    if (load.counter)
    {
        session.enemyRegion = session.targets.front();
    }
    else if (load.siege)
    {
        session.enemyRegion = board::fortress;
    }
    else if (load.regional)
    {
        session.enemyRegion = offensive.at(load.fieldTurn).region;
    }
    else
    {
        session.enemyRegion = static_cast<int>(load.tactical || load.captured);
    }

    Region * last = &session.regions.at(session.enemyRegion);

    if (load.counter && !splitMobile(session, catalog, session.enemyRegion, mobileAttack))
    {
        return false;
    }

    if (!load.attacking && !(load.march && load.tactical) && ((map != last->map.data()) || (last->scenario != load.scenario)))
    {
        return false;
    }

    if (load.arid && !load.attacking &&
        ((strcmp(last->map.data(), "B_ARID1.MPP") != 0) || (session.regions.at(1).neighbors.at(1) != 2) ||
         ((load.victory != 0U) ? (last->enemy.companies != 0U) || (last->retained.left != reg::bytes)
                               : (last->enemy.companies == 0U))))
    {
        return false;
    }

    if (!checkCapturedRegions(session, load) || !checkRegionNames(session))
    {
        return false;
    }

    if (load.defended || load.reserve || load.siege)
    {
        return restoreGarrisons(session, catalog, load) && restoreEnemyForce(catalog, load, last);
    }

    return true;
}

} // namespace save_io
