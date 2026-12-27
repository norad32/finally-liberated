#include "battle/combat/area_damage.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/launch.hpp"
#include "battle/weapons/missile.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdlib>

namespace
{

constexpr int barragePauseMs = 10000;
constexpr int barrageShots = 7;

} // namespace

void weapon_effects::launchBarrage(BattleGame & game, const Unit & unit, Projectile & shot)
{
    shot.missile = Missile::Barrage;
    shot.payload = missile::rollPayload(Dice{game.rng}); // How often it goes on to another tile.
    missile::launch(game, unit, shot);
}

bool weapon_effects::landBarrage(BattleGame & game, Projectile & shot)
{
    auto & battle = *game.session.battle;
    const auto & map = game.session.map;

    if (shot.payload != 0)
    {
        battle.phase.repeatBarrage();
    }
    else
    {
        battle.phase.pause(barragePauseMs);
    }

    shot.area = barrageShots;
    combat::areaHit(game, &shot);

    if (shot.payload == 0)
    {
        return false;
    }

    shot.payload--;
    const int direction = Dice{game.rng}.roll("missile_flight:1") % board::directions;
    auto end = shot.cell;

    for (int i = 0; i < 3; i++)
    {
        end = board::adjacent(end, direction);
    }

    end = combat::clampToMap(map, end);
    int height = 0;
    projectilePosition(&shot, shot.frame, &shot.x, &shot.y, &height);
    shot.height = shot.endHeight = combat_rules::missileRise;
    shot.angle = direction;
    const combat::Point to = combat::tilePoint(map, end);
    shot.dx = to.x - shot.x;
    shot.dy = to.y - shot.y;
    shot.cell = end;
    shot.steps = (std::max(abs(shot.dx), abs(shot.dy)) / Projectile::flightStep) + 1;
    shot.remaining = 1;
    shot.frame = 0;
    return true;
}
