#include "io/save/campaign_regiments.hpp"
#include "fl/battle/army.hpp"
#include "fl/campaign/regiments.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/campaign_turn.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include "io/save/roster.hpp"
#include "io/save/transfer_list.hpp"
#include <cstddef>

namespace save_io
{

bool restoreCampaignRegiments(LoadLog & log, const SavedCampaign & saved, Session & session, const Catalogue & catalogue)
{
    const size_t count = saved.regiments.size();

    if ((count < 1) || (count > session.campaignRegiments.size()))
    {
        return log.reject(LoadFailure::Damaged, "{} regiments", count);
    }

    session.campaignRegimentCount = static_cast<int>(count);

    for (int i = 0; i < session.campaignRegimentCount; i++)
    {
        const Place place{log, "regiment", i + 1};
        CampaignRegiment & campaignRegiment = session.campaignRegiments.at(i);
        const auto bytes = encode(saved.regiments.at(i));
        Reader reader = readerOf(bytes);

        if (!readCampaignRegiment(&campaignRegiment, &reader, &catalogue) ||
            (campaignRegiment.roster.region >= slot_rules::regionLimit))
        {
            return log.reject(LoadFailure::Damaged, "its companies or region don't fit");
        }
    }

    if (!restoreTransferList(saved, session, catalogue))
    {
        return log.reject(LoadFailure::Damaged, "the transfer list doesn't fit");
    }

    const unsigned index = saved.selectedRegiment;

    if (index >= count)
    {
        return log.reject(LoadFailure::Damaged, "the selected regiment doesn't exist");
    }

    selectCampaignRegiment(&session, static_cast<int>(index));

    if ((session.flags & session_flag::defence) != 0)
    {
        const CampaignRegiment & campaignRegiment = session.campaignRegiments.at(index);
        Army & defender = session.armies.at(1);
        defender.roster = campaignRegiment.roster;
        defender.companies = campaignRegiment.companies;
        defender.cards = campaignRegiment.cards;
        defender.company = campaignRegiment.company;
        defender.detachmentSlots = campaignRegiment.detachmentSlots;
        session.armies.front().cards.fill(nullptr);
    }

    return true;
}

} // namespace save_io
