#include "battle/combat/close_combat.hpp"
#include "battle/board/rotation.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <cstddef>

namespace
{

constexpr int defeatScore = 10;
constexpr int contactDelayMs = 330;

/* Hidden AI movement snaps both units into place. This scatters a squad again even
   if it already faces its target. */
bool faceOpponent(BattleGame & game, Unit & unit, const Unit & opponent)
{
    const Battlefield & battlefield = game.battlefield;
    const int direction = tileDirection(
        unit.position.x, unit.position.y, opponent.position.x, opponent.position.y, board::heading(unitFrame(unit)));

    if ((unit.disabledSlots & drive_flag::destroyed) != 0U)
    {
        return false;
    }

    if (((unit.flags & unit_flag::retreating) == 0U) &&
        (((battlefield.turn != battlefield.viewer) && (game.options.watch_ai == 0)) ||
         !hasLineOfSight(battlefield.viewer, unit)))
    {
        unit.position.facing = board::standing(direction);
        unit.arrived = false;
        scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});
        return false;
    }

    return rotateUnit(unit, direction, false);
}

void startPose(Unit & unit)
{
    constexpr int closeCombatPose = 0x100;
    const auto & times = unit.timing->closeCombat.at(static_cast<size_t>(unit.dugIn)).at(board::heading(unit.position.facing));
    unit.recoil = closeCombatPose + (unit.dugIn ? board::dugIn : 0);
    unit.recoilTime = 2 * (times.total() + (times.count * unit.memberDelays.at(board::leader)));
    unit.recoilPending = true;
}

const Weapon * closeCombatWeapon(const Unit & unit)
{
    const UnitType & type = *unit.unitType;

    if ((type.flags & unit_type_flag::strikesWithSecondWeapon) != 0U)
    {
        return unitWeapon(unit, 1);
    }

    return unitWeapon(unit, type.mount.at(1) != 0 ? type.mount.at(1) : type.split);
}

// The animation runs twice. Reports each mark that is reached within the elapsed time.
void strikeAtMarks(const BattleGame & game, const Unit & unit, int remaining, int elapsed)
{
    const auto & times = unit.timing->closeCombat.at(static_cast<size_t>(unit.dugIn)).at(board::heading(unit.position.facing));
    const int delay = unit.memberDelays.at(board::leader);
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
                game.events(battle_event::CloseCombatStrike{
                    .unitIndex = game.battlefield.unitIndex(unit),
                    .weapon = closeCombatWeapon(unit),
                });
            }

            time += frame < times.count ? times.ms.at(frame) + delay : 0;
        }
    }
}

} // namespace

/* Wait for both headings, then install two cycles of the leader's attack SET. Squad
   members have independent one-cycle poses. */
void startCloseCombat(BattleGame & game, Unit & attacker)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if ((static_cast<unsigned>(attacker.target) >= static_cast<unsigned>(battlefield.count)) ||
        !battlefield.units.at(attacker.target).isActive())
    {
        battle->phase.rest();
        return;
    }

    Unit & defender = battlefield.units.at(attacker.target);
    battle->phase.faceEnemy();
    attacker.flags &= ~unit_flag::acted;
    attacker.undo.valid = false;
    attacker.position.facing = board::withHeading(board::charging, board::heading(attacker.position.facing));
    // Both units must keep rotating, even if the first is not done.
    const bool attackerRotates = faceOpponent(game, attacker, defender);
    const bool defenderRotates = faceOpponent(game, defender, attacker);

    if (attackerRotates || defenderRotates)
    {
        return;
    }

    battle->phase.fight();
    battle->markerTime = marker_state::markerAbsent;
    attacker.position.facing = board::withHeading(board::defending, board::heading(attacker.position.facing));
    resolveCloseCombat(attacker, defender, Dice{game.rng}, battle->duel);

    if (((battle->duel.front().traits & combat::specialTrait) != 0U) &&
        (defender.unitType->unitClass() == UnitClass::Infantry) &&
        (binary::parity(Dice{game.rng}.roll("start_assault:1")) != 0))
    {
        battle->duel.at(1).score = -defeatScore;
    }
    else
    {
        attacker.flags &= ~unit_flag::inCloseCombat;
    }

    if (battle->duel.at(1).score != -defeatScore)
    {
        attacker.movement = attacker.uses = 0;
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

/* Record a single casualty observation for the entire losing squad. */
bool closeCombatLoss(BattleGame & game, Unit & unit, int margin, unsigned traits)
{
    if ((traits & 2U) != 0U)
    {
        margin += (Dice{game.rng}.roll("assault_loss:1") % board::dieSides) + 1;
    }

    if (combat::absorbDamage(game, unit, margin) && (((traits & 4U) == 0U) || combat::absorbDamage(game, unit, 0)))
    {
        return false;
    }

    Battle * battle = game.battlefield.battle.get();
    const int before = battle->fallenCount;
    combat::impactLoss(game, unit, "assault_loss:1");

    if (battle->fallenCount > before)
    {
        battle->fallen.at(before).closeCombatBurst = true;
    }

    combat::removeAllMembers(game, unit, true);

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

    if (battle->duel.at(1).score != -defeatScore)
    {
        attacker.engagements++;
        attacker.flags |= unit_flag::inCloseCombat;
    }

    target.engagements++;
    attacker.target = -1;
    const int margin = battle->duel.front().score - battle->duel.at(1).score;

    if (margin < 0)
    {
        closeCombatLoss(game, attacker, -margin, battle->duel.at(1).traits);
    }

    if ((margin > 0) && closeCombatLoss(game, target, margin, battle->duel.front().traits))
    {
        battle->poseTime.at(1) = 0;
        battle->phase.pause(contactDelayMs);
    }
}

/* Only the attacker's callback resolves the duel. A surviving defender can finish before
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

        strikeAtMarks(game, unit, battle->poseTime.at(i), elapsed);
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
            unit.position.facing = board::standing(board::heading(unit.position.facing));
            unit.arrived = false;
            scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});
        }
    }

    const bool attackerMoves = battlefield.units.at(battle->combatant.front()).route.active;

    if ((battle->poseTime.front() == 0) && (battle->poseTime.at(1) == 0) && !attackerMoves &&
        battle->phase.is(Phase::CloseCombat))
    {
        battle->phase.rest();
        game.events(battle_event::OrdersChanged{});
    }
}
