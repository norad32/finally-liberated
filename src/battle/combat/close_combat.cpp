#include "battle/combat/close_combat.hpp"
#include "battle/board/rotation.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/losses.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <cstddef>

namespace
{

constexpr int defeatScore = 10;
constexpr int contactDelayMs = 330;

/* Hidden movement by the computer snaps both units into place. This repositions the squad members again even
   if it already faces its target. */
bool faceOpponent(BattleGame & game, Unit & unit, const Unit & opponent)
{
    const Battlefield & battlefield = game.battlefield;
    const int direction = tileDirection(
        unit.position.x, unit.position.y, opponent.position.x, opponent.position.y, board::facing(unitFrame(unit)));

    if ((unit.disabledWeaponSlotsAndDrive & drive_flag::destroyed) != 0U)
    {
        return false;
    }

    if (((unit.flags & unit_flag::routed) == 0U) &&
        (((battlefield.currentPlayer != battlefield.viewer) && (game.options.watch_ai == 0)) ||
         !hasLineOfSight(battlefield.viewer, unit)))
    {
        unit.position.facing = board::standing(direction);
        unit.arrived = false;
        positionSquadMembers(game, unit);
        return false;
    }

    return rotateUnit(unit, direction, false);
}

void startPose(Unit & unit)
{
    constexpr int closeCombatPose = 0x100;
    const auto & times =
        unit.timing->closeCombat.at(static_cast<size_t>(unit.entrenched)).at(board::facing(unit.position.facing));
    unit.recoil = closeCombatPose + (unit.entrenched ? board::entrenched : 0);
    unit.recoilTime = 2 * (times.total() + (times.count * unit.squadMemberDelays.at(board::squadLeader)));
    unit.recoilPending = true;
}

const Weapon * closeCombatWeapon(const Unit & unit)
{
    const UnitType & type = *unit.unitType;

    if ((type.flags & unit_type_flag::hitsWithSecondWeapon) != 0U)
    {
        return unitWeapon(unit, 1);
    }

    return unitWeapon(unit, type.lastBankStarts.at(1) != 0 ? type.lastBankStarts.at(1) : type.split);
}

void hitAtMarks(const BattleGame & game, const Unit & unit, int remaining, int elapsed)
{
    const auto & times =
        unit.timing->closeCombat.at(static_cast<size_t>(unit.entrenched)).at(board::facing(unit.position.facing));
    const int delay = unit.squadMemberDelays.at(board::squadLeader);
    const int cycle = times.total() + (times.count * delay);
    const int before = (2 * cycle) - remaining;

    for (int run = 0; run < 2; run++)
    {
        int time = run * cycle;

        for (int frame = 0; frame <= times.count; frame++)
        {
            const bool reached = (time <= before + elapsed) && ((time > before) || ((time == 0) && (before == 0)));

            if (reached && ((times.marks & binary::bit(frame)) != 0U))
            {
                game.events(battle_event::CloseCombatHit{
                    .unitIndex = game.battlefield.unitIndex(unit),
                    .weapon = closeCombatWeapon(unit),
                });
            }

            time += frame < times.count ? times.ms.at(frame) + delay : 0;
        }
    }
}

} // namespace

void startCloseCombat(BattleGame & game, Unit & attacker)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if ((static_cast<unsigned>(attacker.target) >= static_cast<unsigned>(battlefield.count)) ||
        !battlefield.units.at(attacker.target).isActive())
    {
        battle->activity.rest();
        return;
    }

    Unit & defender = battlefield.units.at(attacker.target);
    battle->activity.faceEnemy();
    attacker.flags &= ~unit_flag::acted;
    attacker.undo.valid = false;
    attacker.position.facing = board::withFacing(board::charging, board::facing(attacker.position.facing));
    // Both units must keep rotating, even if the first is not done.
    const bool attackerRotates = faceOpponent(game, attacker, defender);
    const bool defenderRotates = faceOpponent(game, defender, attacker);

    if (attackerRotates || defenderRotates)
    {
        return;
    }

    battle->activity.fight();
    battle->markerTime = marker_state::markerAbsent;
    attacker.position.facing = board::withFacing(board::defending, board::facing(attacker.position.facing));
    resolveCloseCombat(attacker, defender, Dice{game.random}, battle->closeCombatScores);

    if (((battle->closeCombatScores.front().traits & combat::specialTrait) != 0U) &&
        (defender.unitType->unitClass() == UnitClass::Infantry) &&
        (binary::parity(Dice{game.random}.roll("start_assault:1")) != 0))
    {
        battle->closeCombatScores.at(1).score = -defeatScore;
    }
    else
    {
        attacker.flags &= ~unit_flag::inCloseCombat;
    }

    if (battle->closeCombatScores.at(1).score != -defeatScore)
    {
        attacker.movementPoints = attacker.shotsRemaining = 0;
    }

    battle->combatant.front() = battlefield.unitIndex(attacker);
    battle->combatant.at(1) = attacker.target;

    for (int i = 0; i < 2; i++)
    {
        Unit & unit = battlefield.units.at(battle->combatant.at(i));
        startPose(unit);
        battle->poseTime.at(i) = unit.recoilTime;
    }
}

namespace
{

bool closeCombatLoss(BattleGame & game, Unit & unit, int margin, unsigned traits)
{
    if ((traits & 2U) != 0U)
    {
        margin += (Dice{game.random}.roll("assault_loss:1") % board::dieSides) + 1;
    }

    if (combat::absorbDamage(game, unit, margin) && (((traits & 4U) == 0U) || combat::absorbDamage(game, unit, 0)))
    {
        return false;
    }

    Battle * battle = game.battlefield.battle.get();
    const int before = battle->lossCount;
    combat::impactLoss(game, unit, "assault_loss:1");

    if (battle->lossCount > before)
    {
        battle->losses.at(before).closeCombatBurst = true;
    }

    combat::removeAllSquadMembers(game, unit, true);

    return true;
}

} // namespace

void finishCloseCombat(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    Unit & attacker = battlefield.units.at(battle->combatant.front());
    Unit & target = battlefield.units.at(battle->combatant.at(1));
    game.events(battle_event::UnitActed{.unitIndex = game.battlefield.unitIndex(attacker), .atTarget = true});

    if (battle->closeCombatScores.at(1).score != -defeatScore)
    {
        attacker.engagements++;
        attacker.flags |= unit_flag::inCloseCombat;
    }

    target.engagements++;
    attacker.target = -1;
    const int margin = battle->closeCombatScores.front().score - battle->closeCombatScores.at(1).score;

    if (margin < 0)
    {
        closeCombatLoss(game, attacker, -margin, battle->closeCombatScores.at(1).traits);
    }

    if ((margin > 0) && closeCombatLoss(game, target, margin, battle->closeCombatScores.front().traits))
    {
        battle->poseTime.at(1) = 0;
        battle->activity.pause(contactDelayMs);
    }
}

/* Only the attacker's callback resolves close combat. A surviving defender can finish before
   or after it. */
void advanceCloseCombat(BattleGame & game, int elapsed)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    for (int i = 0; i < 2; i++)
    {
        if (battle->poseTime.at(i) == 0)
        {
            continue;
        }

        Unit & unit = battlefield.units.at(battle->combatant.at(i));

        if (unit.recoilPending)
        {
            continue;
        }

        hitAtMarks(game, unit, battle->poseTime.at(i), elapsed);
        battle->poseTime.at(i) -= elapsed;

        if (battle->poseTime.at(i) > 0)
        {
            continue;
        }

        battle->poseTime.at(i) = 0;

        if (i == 0)
        {
            finishCloseCombat(game);
        }

        if (!unit.isDestroyed())
        {
            unit.position.facing = board::standing(board::facing(unit.position.facing));
            unit.arrived = false;
            positionSquadMembers(game, unit);
        }
    }

    const bool attackerMoves = battlefield.units.at(battle->combatant.front()).route.active;

    if ((battle->poseTime.front() == 0) && (battle->poseTime.at(1) == 0) && !attackerMoves &&
        battle->activity.is(BattleActivity::CloseCombat))
    {
        battle->activity.rest();
        game.events(battle_event::OrdersChanged{});
    }
}
