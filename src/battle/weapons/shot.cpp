#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/losses.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>

namespace
{

constexpr int penetrationFactor = 15;
constexpr int penetrationScale = 10;

void accumulateHits(Projectile & shot, combat::ImpactResult result)
{
    if (shot.hits == 0)
    {
        shot.land(result);
    }
    else if (result == combat::ImpactResult::Penetrated)
    {
        shot.hits++;
    }
}

Pixel resolveDirectShots(BattleGame & game, const Unit & attacker, Unit & target, int weaponSlotIndex, Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    const Weapon * weapon = shot.weapon;
    /* The initial aim follows the squad leader sprite. Only a penetrating
       hit replaces that point with the centre of the target tile. */
    Pixel aim = weapon::aimAtUnit(battlefield, target, shot.tile);
    shot.flight.endHeight += target.altitude;

    const bool inForceBubble = (attacker.flags & unit_flag::inForceBubble) != 0U;
    // The intended target determines how many shots a unit in a Force Bubble fires at itself.
    const Unit & chosen = inForceBubble ? battlefield.units.at(attacker.target) : target;
    const bool multi = chosen.unitType->isSquad();
    int shots = weapon::shotCount(attacker, weaponSlotIndex);

    if (multi)
    {
        shots *= weapon->rateOfFire;

        if (attacker.unitType->isInfantry())
        {
            shots = std::min(shots, combat::survivors(attacker));
        }
    }

    const int chance = hitChance(battlefield, attacker, target, weaponSlotIndex);
    std::optional<TilePosition> deflection;

    while ((shots-- > 0) && (multi || (shot.hits == 0)))
    {
        const int roll = Dice{game.random}.roll(shot.hits > 0 ? "raw_attack_target:3" : "raw_attack_target:2") % board::percent;

        if ((roll <= chance) || (inForceBubble && (shot.hits == 0)))
        {
            const combat::Impact impact = combat::impact(game, &attacker, target, *weapon, aim);
            accumulateHits(shot, impact.result);
            shot.flight.endHeight += impact.heightOffset;
            aim = impact.nextAim();
            deflection = impact.deflection;
        }
    }

    if (deflection && (shot.result == combat::ImpactResult::Deflected))
    {
        shot.redirected = true;
        shot.tile = Position{.x = deflection->column, .y = deflection->row};
        return combat::tilePoint(battlefield.map, shot.tile);
    }

    return shot.hits > 0 ? combat::tilePoint(battlefield.map, target.position) : aim;
}

void resolveImpact(BattleGame & game, const Projectile & shot, Unit & target)
{
    Battlefield & battlefield = game.battlefield;

    if (shot.result == combat::ImpactResult::Intercepted)
    {
        game.events(battle_event::ShieldHit{.unitIndex = battlefield.unitIndex(target)});
        combat::shieldHit(game, target, *shot.weapon, true);
    }
    else if (shot.result == combat::ImpactResult::Stopped)
    {
        game.events(battle_event::ArmourHit{.unitIndex = battlefield.unitIndex(target)});

        if (penetrationFactor * shot.weapon->penetration / penetrationScale >
            combat::averageArmour(battlefield.units.at(shot.source), target))
        {
            int16_t & loss = battlefield.armies.at(target.armyIndex).losses.at(target.detachment);
            loss = chargeLoss(loss, target, 3);
        }
    }
    else if (combat::absorbDamage(game, target, 1))
    {
        game.events(battle_event::ArmourHit{.unitIndex = battlefield.unitIndex(target)});
    }
    else
    {
        combat::impactLoss(game, target, "resolve_projectile:1");
        const int squadMembers = target.unitType->isInfantry() ? shot.hits : 1;

        for (int i = 1; i < squadMembers; i++)
        {
            combat::applyLoss(game, target, "resolve_projectile:2");
        }
    }
}

} // namespace

void weapon::fireShot(BattleGame & game, const Unit & unit, Unit & target, int weaponSlotIndex, Projectile & shot)
{
    weapon::project(
        game.battlefield, unit, weaponSlotIndex, shot, resolveDirectShots(game, unit, target, weaponSlotIndex, shot));
}

void weapon::landShot(BattleGame & game, const Projectile & shot)
{
    if (shot.result == combat::ImpactResult::None)
    {
        return;
    }

    auto & battlefield = game.battlefield;
    auto & target = battlefield.units.at(shot.target);
    auto & battle = *battlefield.battle;

    if (!battle.activity.is(BattleActivity::UnitDone))
    {
        battle.activity.pause(combat::pauseMs);
    }

    if (!target.isDestroyed())
    {
        resolveImpact(game, shot, target);
    }
}
