#include "fl/battle/map.hpp"
#include "fl/game.hpp"
#include "fl/session.hpp"
#include "ui/quick.hpp"

void ReleaseQuick::operator()(QuickGame * quick) const noexcept
{
    delete quick;
}

void closeQuick(Game * game)
{
    game->setup.browse.cancel();
    game->setup.update.cancel();
    game->quick.reset();
    Session * session = &game->session;

    if ((session->regionFile.bytes != nullptr) && !session->strategicMap)
    {
        session->view.wallpapers = {};
        const int w = session->map.width;
        const int h = session->map.height;
        freeMap(session->map);
        session->map.width = w;
        session->map.height = h;
    }
}
