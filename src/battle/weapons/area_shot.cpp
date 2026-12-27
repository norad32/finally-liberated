#include "battle/combat/force_field.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/volley.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"

namespace
{

/* Consume the direction even for a zero-length scatter. */
void scatterAim(const Map & map, Dice dice, Position & cell)
{
    if ((dice.roll("scatter_aim:1") % 3) == 0)
    {
        return;
    }

    const int first = dice.roll("scatter_aim:2");
    int steps = binary::masked(first + 1, static_cast<unsigned>(dice.roll("scatter_aim:3") + 3) & 3U);
    const int direction = binary::masked(dice.roll("scatter_aim:4"), board::directionMask);

    while ((steps--) != 0)
    {
        cell = board::adjacent(cell, direction);
    }

    cell = combat::clampToMap(map, cell);
}

combat::Point aimAreaShot(BattleGame & game, const Unit & left, const Unit * target, int slot, Projectile & shot)
{
    const MatchState & session = game.session;
    shot.area = volley::shotCount(left, slot) * shot.weapon->multiplier;

    if (!lineOfSight(&session.map,
                     left.position.x,
                     left.position.y,
                     sightHeight(left),
                     shot.cell.x,
                     shot.cell.y,
                     (target != nullptr) ? sightHeight(*target) : 0))
    {
        scatterAim(game.session.map, Dice{game.rng}, shot.cell);
    }

    shot.redirected = session.battle->fields && ((left.flags & unit_flag::titan) == 0U) &&
                      combat::coveredByField(&session.map, shot.cell) && ((Dice{game.rng}.roll("intercept_cell:1") % 3) != 0);
    return combat::tilePoint(session.map, shot.cell);
}

} // namespace

void weapon_effects::fireAreaShot(BattleGame & game, const Unit & unit, const Unit * target, int slot, Projectile & shot)
{
    volley::project(game.session, unit, slot, shot, aimAreaShot(game, unit, target, slot, shot));
}
