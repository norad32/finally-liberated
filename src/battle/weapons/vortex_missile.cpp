#include "battle/weapons/vortex_missile.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/losses.hpp"
#include "battle/weapons/missile.hpp"
#include "battle/weapons/moving_barrage_tiles.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <utility>

void weapon::launchVortex(BattleGame & game, const Unit & unit, Projectile & shot)
{
    weapon::scatterVortex(game, shot);
    weapon::launchMissile(game, unit, shot);
}

void weapon::markVortex(Map & map, Position centre)
{
    weapon::markMovingBarrage(map, centre);
}

void weapon::scatterVortex(BattleGame & game, Projectile & shot)
{
    auto & map = game.battlefield.map;
    auto & end = shot.tile;

    if (((Dice{game.random}.roll("launch_special:5") % 3) != 0) || weapon::inMovingBarrage(map, end))
    {
        constexpr unsigned scatterMask = 9U;
        const auto first = static_cast<unsigned>(Dice{game.random}.roll("launch_special:6") + 7);
        const auto second = static_cast<unsigned>(Dice{game.random}.roll("launch_special:7"));
        int steps = static_cast<int>((first & second & scatterMask) >> 2U);
        const int direction = Dice{game.random}.roll("launch_special:8") % board::directions;

        if (weapon::inMovingBarrage(map, end) && (steps == 0))
        {
            steps++;
        }

        while (steps > 0)
        {
            end = board::adjacent(end, direction);
            steps -= static_cast<int>(!weapon::inMovingBarrage(map, end));
        }
    }

    const int bottom = map.height - weapon::bottomMargin;
    auto & vortex = shot.data.emplace<VortexShot>();
    vortex.offMap = (end.x < 0) || (end.x >= map.width) || (end.y < -1) || (end.y > bottom);
    end.x = std::clamp(end.x, 0, map.width - 1);
    end.y = end.y < -1 ? -map_limits::rowBias : std::min(end.y, bottom);
    // The original snapshots terrain at launch, before other shots can change it.
    vortex.ground.terrain.fill(board::barrageTerrain);
    vortex.ground.height.fill(board::barrageTerrain);
    weapon::snapshot(map, end, vortex.ground, true);
}

void weapon::landVortex(BattleGame & game, const Projectile & shot)
{
    auto & battle = *game.battlefield.battle;

    const auto & vortex = std::get<VortexShot>(shot.data);

    if (vortex.offMap || std::cmp_greater_equal(battle.movingBarrageCount, battle.movingBarrages.size()))
    {
        return;
    }

    battle.activity.pause(weapon::startDelayMs);
    battle.movingBarrages.at(battle.movingBarrageCount++) = MovingBarrage{
        .weapon = shot.weapon,
        .centre = shot.tile,
        .owner = game.battlefield.currentPlayer,
        .state = 3,
        .snapshot = vortex.ground,
        .vortex = true,
    };
}

namespace
{

void vortexLoss(BattleGame & game, Unit & unit)
{
    // Vortex victims make the usual loss sound, but never roll a falling
    // direction or enter the saved wreck list. The burst has its own lifetime.
    const bool infantry = unit.unitType->unitClass() == UnitClass::Infantry;

    while (infantry && (combat::survivors(unit) > 1))
    {
        combat::removeSquadMember(game, unit, false);
        game.events(battle_event::SquadMemberLost{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    const char * site = infantry ? "barrage_event:1" : "barrage_event:2";

    if (!infantry && unit.isTitan())
    {
        site = "barrage_event:3";
    }

    game.events(battle_event::ActionTraced{.site = site, .unitIndex = game.battlefield.unitIndex(unit)});

    if (!unit.isDestroyed())
    {
        combat::removeSquadMember(game, unit, false);
        game.events(battle_event::SquadMemberLost{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    if (!infantry)
    {
        game.events(battle_event::VehicleSwallowed{.unitIndex = game.battlefield.unitIndex(unit)});
    }
}

void vortexHits(BattleGame & game, Unit & titan, const Weapon & weapon)
{
    const int rolls = 1 + (Dice{game.random}.roll("barrage_event:4") % 5);

    for (int i = 0; i < rolls; i++)
    {
        const auto result = combat::impact(game, &titan, titan, weapon).result;

        if (result == combat::ImpactResult::Intercepted)
        {
            game.events(battle_event::ShieldHit{.unitIndex = game.battlefield.unitIndex(titan)});
            combat::shieldHit(game, titan, weapon, true);
        }
        else if (result == combat::ImpactResult::Penetrated)
        {
            if (combat::absorbDamage(game, titan, 1))
            {
                game.events(battle_event::ArmourHit{.unitIndex = game.battlefield.unitIndex(titan)});
            }
            else
            {
                vortexLoss(game, titan);
            }
        }
    }
}

void driftVortex(BattleGame & game, MovingBarrage & vortex)
{
    auto & map = game.battlefield.map;
    const auto from = vortex.centre;
    const int direction = Dice{game.random}.roll("barrage_event:1") % board::directions;
    const int distance = 1 + (Dice{game.random}.roll("barrage_event:2") % 3);
    weapon::snapshot(map, from, vortex.snapshot, false);

    for (int i = 0; i < distance; i++)
    {
        const Position next = board::adjacent(vortex.centre, direction);

        if (mapTile(map, next.x, next.y) == nullptr)
        {
            break;
        }

        vortex.centre = Position{.x = next.x, .y = next.y};
    }

    weapon::snapshot(map, vortex.centre, vortex.snapshot, true);
    constexpr int step = 10;
    const int dx = (vortex.centre.x - from.x) * board::tilePixels;
    const int dy = screenY(map, vortex.centre) - screenY(map, from);
    vortex.drift = Flight{
        .x = from.x * board::tilePixels,
        .y = screenY(map, from),
        .dx = dx,
        .dy = dy,
        .height = weapon::launchHeight,
        .endHeight = board::elevationStep,
        .travelStep = step,
    };
    vortex.drift.steps = vortex.drift.wholeSteps();
    vortex.state = 3;
    vortex.delay = weapon::delayMs;
    vortex.stage = MovingBarrageStage::Drifting;
}

} // namespace

void weapon::vortexDamage(BattleGame & game, const MovingBarrage & vortex)
{
    auto & battlefield = game.battlefield;

    for (int i = 0; i < battlefield.count; i++)
    {
        auto & unit = battlefield.units.at(i);

        if (!unit.isActive() || (staggeredDistance(unit.position, vortex.centre) + unit.altitude > 1))
        {
            continue;
        }

        if (!unit.isTitan())
        {
            vortexLoss(game, unit);
        }
        else
        {
            vortexHits(game, unit, *vortex.weapon);
        }
    }
}

void weapon::resolveVortex(BattleGame & game, MovingBarrage & vortex)
{
    auto & battle = *game.battlefield.battle;
    auto & map = game.battlefield.map;

    if (!battle.activity.is(BattleActivity::MovingBarrages))
    {
        battle.activity.pause(weapon::startDelayMs);
    }

    vortex.frame = vortex.delay = 0;

    if (vortex.state < 2)
    {
        weapon::snapshot(map, vortex.centre, vortex.snapshot, false);
        vortex.action = 2;
        vortex.stage = MovingBarrageStage::Expiring;
        return;
    }

    weapon::markMovingBarrage(map, vortex.centre);
    weapon::vortexDamage(game, vortex);
    vortex.action = 1;

    if (vortex.state >= 4)
    {
        driftVortex(game, vortex);
        return;
    }

    vortex.state = Dice{game.random}.roll("barrage_event:3") % board::dieSides;
    vortex.stage = MovingBarrageStage::Settling;
}

void weapon::tickVortexDrift(BattleGame & game, MovingBarrage & vortex, int elapsed)
{
    const auto & times = game.battlefield.battle->timing.vortex.at(vortex.action);
    vortex.delay -= elapsed;

    while (vortex.delay <= 0)
    {
        if (vortex.drift.frame == vortex.drift.steps)
        {
            resolveVortex(game, vortex);
            return;
        }

        constexpr int driftFrames = 10;
        vortex.frame = vortex.drift.frame++ % driftFrames;
        vortex.delay += times.ms.at(vortex.frame);
    }
}
