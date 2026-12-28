#include "battle/combat/area_damage.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/weapons/missile.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int barragePauseMs = 10000;
constexpr int barrageShots = 7;

} // namespace

void weapon::launchBarrageMissile(BattleGame & game, const Unit & unit, Projectile & shot)
{
    shot.data = BarrageShot{.hops = weapon::rollPayload(Dice{game.random})};
    weapon::launchMissile(game, unit, shot);
}

bool weapon::landBarrageMissile(BattleGame & game, Projectile & shot)
{
    auto & battle = *game.battlefield.battle;
    const auto & map = game.battlefield.map;

    int & hops = std::get<BarrageShot>(shot.data).hops;

    if (hops != 0)
    {
        battle.activity.repeatBarrage();
    }
    else
    {
        battle.activity.pause(barragePauseMs);
    }

    shot.area = barrageShots;
    combat::areaHit(game, shot);

    if (hops == 0)
    {
        return false;
    }

    hops--;
    const int direction = Dice{game.random}.roll("missile_flight:1") % board::directions;
    auto end = shot.tile;

    for (int i = 0; i < 3; i++)
    {
        end = board::adjacent(end, direction);
    }

    end = combat::clampToMap(map, end);
    Flight & flight = shot.flight;
    const Pixel start = projectilePosition(flight, flight.frame).point;
    flight.x = start.x;
    flight.y = start.y;
    flight.height = flight.endHeight = combat::missileRise;
    flight.angle = direction;
    const Pixel to = combat::tilePoint(map, end);
    flight.dx = to.x - flight.x;
    flight.dy = to.y - flight.y;
    shot.tile = end;
    flight.steps = flight.wholeSteps() + 1;
    flight.remaining = 1;
    flight.frame = 0;
    return true;
}
