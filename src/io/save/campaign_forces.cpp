#include "io/save/campaign_forces.hpp"
#include "fl/battle/army.hpp"
#include "fl/campaign/forces.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/campaign_stage.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include "io/save/reserves.hpp"
#include "io/save/roster.hpp"
#include <cstddef>

namespace save_io
{

bool restoreCampaignForces(LoadLog & log, const SavedCampaign & saved, Session & session, const Catalog & catalog)
{
    const size_t count = saved.regiments.size();

    if ((count < 1) || (count > session.forces.size()))
    {
        return log.reject(LoadFailure::Damaged, "{} regiments", count);
    }

    session.forceCount = static_cast<int>(count);

    for (int i = 0; i < session.forceCount; i++)
    {
        const Place place{log, "regiment", i + 1};
        CampaignForce & force = session.forces.at(i);
        const auto bytes = encode(saved.regiments.at(i));
        Reader reader = readerOf(bytes);

        if (!readForce(&force, &reader, &catalog) || (force.roster.region >= slot_rules::regionLimit))
        {
            return log.reject(LoadFailure::Damaged, "its companies or region don't fit");
        }
    }

    if (!restoreReserves(saved, session, catalog))
    {
        return log.reject(LoadFailure::Damaged, "the reserves don't fit");
    }

    const unsigned index = saved.selectedRegiment;

    if (index >= count)
    {
        return log.reject(LoadFailure::Damaged, "the selected regiment doesn't exist");
    }

    selectForce(&session, static_cast<int>(index));

    if ((session.flags & session_flag::defense) != 0)
    {
        // The attacker is side zero. The defending regiment keeps its sparse slots on side one.
        const CampaignForce & force = session.forces.at(index);
        Army & defender = session.armies.at(1);
        defender.roster = force.roster;
        defender.companies = force.companies;
        defender.cards = force.cards;
        defender.company = force.company;
        defender.slots = force.slots;
        session.armies.front().cards.fill(nullptr);
    }

    return true;
}

} // namespace save_io
