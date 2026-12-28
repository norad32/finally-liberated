#include "io/save/campaign_forces.hpp"
#include "fl/battle/army.hpp"
#include "fl/campaign/forces.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "io/save/campaign_stage.hpp"
#include "io/save/format.hpp"
#include "io/save/reserves.hpp"
#include "io/save/roster.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"

namespace save_io
{

void writeCampaignForces(Writer & writer, const Session & session)
{
    writeCampaignRosters(writer, session);
    writeReserves(writer, session);
    put32(&writer, session.force_index);
}

bool readCampaignForces(SaveReader & reader, Session & session, const Catalog & catalog)
{
    const unsigned count = dword(&reader);

    if ((count < 1) || (count > session.forces.size()))
    {
        return reader.reject(LoadFailure::Damaged, "{} regiments", count);
    }

    session.forceCount = static_cast<int>(count);

    for (int i = 0; i < session.forceCount; i++)
    {
        const Place place{reader, "regiment", i + 1};
        CampaignForce & force = session.forces.at(i);

        if (!readForce(&force, &reader, &catalog) || (force.roster.region >= slot_rules::regionLimit))
        {
            return reader.reject(LoadFailure::Damaged, "its companies or region don't fit");
        }
    }

    if (!readReserves(reader, session, catalog))
    {
        return reader.reject(LoadFailure::Damaged, "the reserves don't fit");
    }

    const unsigned index = dword(&reader);

    if (reader.failed || (index >= count))
    {
        return reader.reject(LoadFailure::Damaged, "the selected regiment doesn't exist");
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
