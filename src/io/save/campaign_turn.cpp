#include "io/save/campaign_turn.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/session.hpp"
#include "io/save/header.hpp"
#include <algorithm>
#include <span>
#include <string_view>
#include <utility>

namespace save_io
{

bool restoreProgress(Session & session, const header_file::CampaignRecord & record)
{
    constexpr int hardest = 150;
    const bool defending = (session.flags & session_flag::defence) != 0;

    if ((session.difficulty < 1) || (session.difficulty > hardest) || (session.resourcePoints < 0) ||
        ((session.armyType != army_type::imperial) && (session.armyType != army_type::ork)) ||
        (defending && (record.targets.front() >= map_limits::regionCount)))
    {
        return false;
    }

    session.scenes_seen = record.scenesSeen;
    session.scenes_requested = record.scenesRequested;
    session.unlocks = record.unlocks;
    session.targets = record.targets;
    session.campaignTurn = record.campaignTurn;
    session.substep = record.substep;
    session.victory = record.victory != 0U;
    session.noCompanyCommander = record.noCompanyCommander != 0U;
    return true;
}

void restoreLastBattlefield(Session & session, unsigned scenario)
{
    if ((session.flags & session_flag::defence) != 0)
    {
        session.enemyRegion = session.targets.front();
        return;
    }

    constexpr std::string_view folder = "mpp\\";
    const MapPath stored = savedPath(session.savedProgress);
    std::string_view map{stored.data()};
    map.remove_prefix(std::min(map.size(), folder.size()));
    session.enemyRegion = session.campaignRegiments.at(session.campaignRegimentIndex).roster.region;
    int best = 0;

    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region & region = session.regions.at(i);

        if ((map != region.map.data()) || std::cmp_not_equal(region.scenario, scenario))
        {
            continue;
        }

        const auto stands = [i](const CampaignRegiment & campaignRegiment)
        { return std::cmp_equal(campaignRegiment.roster.region, i); };
        const bool visited =
            std::ranges::any_of(std::span{session.campaignRegiments}.first(session.campaignRegimentCount), stands);
        const int match = 1 + static_cast<int>(region.enemy.companies == 0U) + static_cast<int>(visited);

        if (match > best)
        {
            best = match;
            session.enemyRegion = i;
        }
    }
}

} // namespace save_io
