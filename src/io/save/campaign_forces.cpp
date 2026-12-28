#include "io/save/campaign_forces.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/campaign/forces.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/session.hpp"
#include "io/save/campaign_stage.hpp"
#include "io/save/format.hpp"
#include "io/save/reserves.hpp"
#include "io/save/roster.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <utility>

namespace save_io
{

namespace
{

namespace reg = regiment_record;

constexpr int rearRegion = 16;

/* After income, a regiment can spend its renewed action by moving to a
   friendly neighbor instead of fighting. Check both the link and the
   conquest history; an empty off-map reserve is not a destination. */
bool friendlyStep(const Session & session, int origin, int target, int conquered)
{
    if ((target < 0) || (target >= slot_rules::regionLimit) || (session.regions.at(target).enemy.companies != 0U) ||
        (session.regions.at(target).retainedCount != 1) || (session.regions.at(target).retained.left != reg::bytes))
    {
        return false;
    }

    bool held = target == 0;

    for (int i = 0; i <= conquered; i++)
    {
        if (offensive.at(i).region == target)
        {
            held = true;
        }
    }

    if (!held)
    {
        return false;
    }

    for (int i = 0; i < board::directions; i++)
    {
        if (session.regions.at(origin).neighbors.at(i) == target)
        {
            return true;
        }
    }

    return false;
}

bool checkForceHome(const Session & session, const CampaignForce * force)
{
    const int home = force->roster.region;
    return (home <= 1) && ((session.stage != 1) || (force->actions == home)) &&
           ((home != 0) || friendlyStep(session, 1, home, 0));
}

bool checkMarchHome(const Session & session, bool march, const CampaignForce * force)
{
    if (march)
    {
        const int home = force->roster.region;

        if ((home < 1) || (home > board::fortress) || (session.regions.at(home).enemy.companies != 0U) ||
            (session.regions.at(home).retained.left != reg::bytes))
        {
            return false;
        }
    }

    return true;
}

bool checkForceStatus(const CampaignForce * force)
{
    for (int j = 0; (j < board::detachmentSlots) && (force->cards.at(j) != nullptr); j++)
    {
        if (std::cmp_not_equal(force->roster.strength.at(j), force->cards.at(j)->count))
        {
            return false;
        }
    }

    return true;
}

bool onlySelectedForceSpentAction(const Session & session, unsigned index)
{
    for (int i = 0; i < session.forceCount; i++)
    {
        if (session.forces.at(i).actions != static_cast<int>(std::cmp_not_equal(i, index)))
        {
            return false;
        }
    }

    return true;
}

bool selectDefendingForce(Session & session, bool counter, bool reserve, unsigned index)
{
    if (counter)
    {
        /* The attacker is side zero. Keep the strategic index and its
           sparse slots, but validate the defending detachments on side one. */
        if (index != static_cast<unsigned>(reserve))
        {
            return false;
        }

        const CampaignForce * force = &session.forces.at(index);
        session.armies.at(1).roster = force->roster;
        session.armies.at(1).companies = force->companies;
        session.armies.at(1).cards = force->cards;
        session.armies.at(1).company = force->company;
        session.armies.at(1).slots = force->slots;
        session.armies.front().cards.fill(nullptr);
    }

    return true;
}

struct ForcePosition
{
    int region;
    int actions;
};

ForcePosition expectedForce(const Session & session, const CampaignLoad & load, int i)
{
    if ((load.attacking || (load.capturedTurn > 4)) && (i == 2))
    {
        return {.region = rearRegion, .actions = 1};
    }

    int region = load.regional && (i != 0) ? session.enemyRegion : static_cast<int>(load.captured);
    int actions = load.captured ? session.stage : static_cast<int>(!load.tactical);

    if (load.regional)
    {
        actions = static_cast<int>((i == 0) || std::cmp_greater(session.stage, load.capturedTurn));
    }

    if (load.counter)
    {
        actions = 1;
    }
    else if (load.attacking)
    {
        if (i == 1)
        {
            region = offensive.at(load.capturedTurn).region;
        }
    }
    else if (load.siege && (i == 1))
    {
        region = slot_rules::frontier;
        actions = static_cast<int>((session.stage == slot_rules::defenseStage) && !load.tactical);
    }

    return {.region = region, .actions = actions};
}

bool readCampaignForce(SaveReader & reader, Session & session, const Catalog & catalog, const CampaignLoad & load, int i)
{
    CampaignForce * force = &session.forces.at(i);
    const auto [region, actions] = expectedForce(session, load, i);

    if (!readForce(force, &reader, &catalog))
    {
        return false;
    }

    /* Both armies finish the first conquest in Kotslev with no
       action. One income later, moving to Zhukov requires changing
       BOTH the location and action. Later turns can renew in place. */
    if (load.captured && !load.regional && !load.tactical && (load.victory != 0U) && (session.stage != 0U))
    {
        if (!checkForceHome(session, force))
        {
            return false;
        }
    }
    else if (((!load.attacking && (force->actions != actions)) ||
              (!load.march && std::cmp_not_equal(force->roster.region, region))) &&
             (!load.regional || load.tactical || (load.victory == 0U) || load.siege || load.reserve || (actions == 0) ||
              (force->actions != 0) || !friendlyStep(session, region, force->roster.region, load.capturedTurn)))
    {
        return false;
    }

    if (!checkMarchHome(session, load.march, force))
    {
        return false;
    }

    if ((!load.regional || (i != 1)) && !checkForceStatus(force))
    {
        return false;
    }

    return true;
}

} // namespace

void writeCampaignForces(Writer & writer, const Session & session)
{
    writeCampaignRosters(writer, session);
    writeReserves(writer, session);
    put32(&writer, session.force_index);
}

bool readCampaignForces(SaveReader & reader, Session & session, const Catalog & catalog, const CampaignLoad & load)
{
    const int earlyForces = 1 + static_cast<int>(load.captured && (load.victory != 0U));
    session.forceCount = load.capturedTurn >= 4 ? 3 : earlyForces;

    if (dword(&reader) != static_cast<unsigned>(session.forceCount))
    {
        return false;
    }

    for (int i = 0; i < session.forceCount; i++)
    {
        if (!readCampaignForce(reader, session, catalog, load, i))
        {
            return false;
        }
    }

    if (!readReserves(reader, session, catalog))
    {
        return false;
    }

    const unsigned index = dword(&reader);

    if (reader.failed || std::cmp_greater_equal(index, session.forceCount) || (load.siege && load.tactical && (index != 1)))
    {
        return false;
    }

    /* All other regiments still have their action. A newly
       awarded regiment may lead instead of the veteran column. */
    if (load.attacking && !onlySelectedForceSpentAction(session, index))
    {
        return false;
    }

    selectForce(&session, static_cast<int>(index));

    return selectDefendingForce(session, load.counter, load.reserve, index);
}

} // namespace save_io
