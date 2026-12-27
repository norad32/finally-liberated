#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/volley.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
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

// Returns where the shot ends.
Pixel resolveDirectShots(BattleGame & game, const Unit & left, Unit & target, int slot, Projectile & shot)
{
    const MatchState & session = game.session;
    const Weapon * weapon = shot.weapon;
    /* The initial aim follows the leader sprite. Only a penetrating
       hit replaces that point with the center of the target tile. */
    Pixel aim = combat::tilePoint(session.map, shot.cell);
    aim.y -= target.altitude;

    if (target.isSquad())
    {
        const Pixel offset = memberOffset(target, session.viewOf(target), board::leader);
        aim.x += offset.x;
        aim.y += offset.y;
    }

    const bool multi = target.unitType->isSquad();
    int shots = volley::shotCount(left, slot);

    if (multi)
    {
        shots *= weapon->multiplier;

        if (left.isSquad())
        {
            shots = std::min(shots, combat_rules::survivors(&left));
        }
    }

    const int chance = hitChance(&session, &left, &target, slot);
    std::optional<Tile> deflection;

    while ((shots-- > 0) && (multi || (shot.hits == 0)))
    {
        if (Dice{game.rng}.roll(shot.hits > 0 ? "raw_attack_target:3" : "raw_attack_target:2") % board::percent <= chance)
        {
            const combat::Impact impact = combat::impact(game, &left, &target, weapon, aim);
            accumulateHits(shot, impact.result);
            aim = impact.nextAim();
            deflection = impact.deflection;
        }
    }

    if (deflection && (shot.result == combat::ImpactResult::Deflected))
    {
        shot.redirected = true;
        shot.cell = Position{.x = deflection->column, .y = deflection->row};
        return combat::tilePoint(session.map, shot.cell);
    }

    return shot.hits > 0 ? combat::tilePoint(session.map, target.position) : aim;
}

void resolveImpact(BattleGame & game, const Projectile & shot, Unit * target)
{
    MatchState & session = game.session;

    if (shot.result == combat::ImpactResult::Intercepted)
    {
        game.events(battle_event::ShieldHit{.unitIndex = session.unitIndex(target)});
        combat_effects::shieldHit(&game, target, shot.weapon, true);
    }
    else if (shot.result == combat::ImpactResult::Stopped)
    {
        game.events(battle_event::ArmourHit{.unitIndex = session.unitIndex(target)});

        if (penetrationFactor * shot.weapon->penetration / penetrationScale >
            combat::averageArmour(&session.units.at(shot.source), target))
        {
            int16_t & loss = session.armies.at(target->side).losses.at(target->detachment);
            loss = chargeLoss(loss, target, 3);
        }
    }
    else if (combat::absorbDamage(game, target, 1))
    {
        game.events(battle_event::ArmourHit{.unitIndex = session.unitIndex(target)});
    }
    else
    {
        combat::impactLoss(game, target, "resolve_projectile:1");
        const int members = target->isSquad() ? shot.hits : 1;

        for (int i = 1; i < members; i++)
        {
            combat::casualty(game, target, "resolve_projectile:2");
        }
    }
}

} // namespace

void weapon_effects::fireShot(BattleGame & game, const Unit & unit, Unit & target, int slot, Projectile & shot)
{
    volley::project(game.session, unit, slot, shot, resolveDirectShots(game, unit, target, slot, shot));
}

void weapon_effects::landShot(BattleGame & game, const Projectile & shot)
{
    if (shot.result == combat::ImpactResult::None)
    {
        return;
    }

    auto & session = game.session;
    auto & target = session.units.at(shot.target);
    auto & battle = *session.battle;

    if (!battle.phase.is(Phase::UnitDone))
    {
        battle.phase.pause(combat_rules::pauseMs);
    }

    if (!target.isDestroyed())
    {
        resolveImpact(game, shot, &target);
    }
}
