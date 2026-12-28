#include "fl/battle/map.hpp"
#include "fl/game.hpp"
#include "fl/session.hpp"
#include "ui/quick.hpp"
#include <algorithm>

void ReleaseQuick::operator()(QuickGame * quick) const noexcept
{
    delete quick;
}

int chosenCompany(const QuickGame & quick)
{
    const auto exists = [](const Company & company) { return company.companyCommander != nullptr; };

    if (exists(quick.companies.at(quick.slot)))
    {
        return quick.slot;
    }

    const auto * const first = std::ranges::find_if(quick.companies, exists);
    return first == quick.companies.end() ? quick.slot : static_cast<int>(first - quick.companies.begin());
}

void closeQuick(Game * game)
{
    game->setup.browse.cancel();
    game->setup.update.cancel();
    game->quick.reset();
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
