#include "battle_view/view.hpp"
#include "fl/game.hpp"
#include "fl/surface.hpp"

void map_input::scrollAtEdge(Game & game)
{
    auto & session = game.session;

    if (!game.keyboard_focus || !session.view.pointerOnMap)
    {
        return;
    }

    const bool strategic = game.screen == Screen::StrategicMap;
    const int nearMargin = strategic ? 4 : 1;
    constexpr int strategicFarMargin = 6;
    const int farMargin = strategic ? strategicFarMargin : 1;
    const int dx = static_cast<int>(game.x >= canvas::width - farMargin) - static_cast<int>(game.x < nearMargin);
    const int dy = static_cast<int>(game.y >= canvas::height - farMargin) - static_cast<int>(game.y < nearMargin);

    if (strategic)
    {
        map_input::scrollStrategicMap(session, dx, dy);
        return;
    }

    if ((game.screen != Screen::Deploy) &&
        ((game.screen != Screen::Battle) || (session.currentPlayer != session.viewer) || !session.battle->activity.idle()))
    {
        return;
    }

    if ((dx == 0) && (dy == 0))
    {
        session.view.edgeTicks = 0;
        return;
    }

    if (session.view.edgeTicks == 1)
    {
        session.view.edgeTicks++;
        return;
    }

    if (session.view.edgeTicks == 0)
    {
        session.view.edgeTicks++;
    }

    const int left = session.left;
    const int top = session.top;
    session.left += dx;
    session.top += dy;
    battle_view::boundScroll(session);

    if (session.battle && ((left != session.left) || (top != session.top)))
    {
        session.battleView->picked = false;
        session.battleView->repaint = true;
        session.battleView->await_hover = true;
    }
}
