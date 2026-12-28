#include "fl/battle/map.hpp"
#include "fl/game.hpp"
#include "fl/session.hpp"
#include "ui/quick_battle.hpp"
#include <algorithm>

void ReleaseQuickBattle::operator()(QuickBattleSetup * quickBattleSetup) const noexcept
{
    delete quickBattleSetup;
}

int chosenCompany(const QuickBattleSetup & quickBattleSetup)
{
    const auto exists = [](const Company & company) { return company.companyCommander != nullptr; };

    if (exists(quickBattleSetup.companies.at(quickBattleSetup.companySlot)))
    {
        return quickBattleSetup.companySlot;
    }

    const auto * const first = std::ranges::find_if(quickBattleSetup.companies, exists);
    return first == quickBattleSetup.companies.end() ? quickBattleSetup.companySlot
                                                     : static_cast<int>(first - quickBattleSetup.companies.begin());
}

void closeQuickBattle(Game * game)
{
    game->setup.browse.cancel();
    game->setup.update.cancel();
    game->quickBattleSetup.reset();
    Session * session = &game->session;

    if ((session->regionCount != 0) && !session->strategicMap)
    {
        session->view.wallpapers = {};
        const int w = session->map.width;
        const int h = session->map.height;
        freeMap(session->map);
        session->map.width = w;
        session->map.height = h;
    }
}
