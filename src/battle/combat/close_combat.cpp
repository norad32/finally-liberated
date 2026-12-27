#include "battle/combat/close_combat.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/movement/step.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <cstddef>

namespace
{

constexpr int defeatScore = 10;
constexpr int contactDelayMs = 330;

} // namespace

namespace
{

/* Hidden AI movement snaps both units into place. This scatters a squad again even
   if it already faces its target. */
bool faceOpponent(BattleGame & game, Unit * attacker, const Unit * target)
{
    const MatchState * session = &game.session;
    const int d = tileDirection(attacker->position.x,
                                attacker->position.y,
                                target->position.x,
                                target->position.y,
                                board::heading(unitFrame(attacker)));

    if ((attacker->disabled_slots & drive_flag::destroyed) != 0U)
    {
        return false;
    }

    if (((attacker->flags & unit_flag::retreating) == 0U) &&
        (((session->turn != session->owner) && (game.options.watch_ai == 0)) || !isSeenBy(*attacker, session->owner)))
    {
        attacker->position.facing = board::standing(d);
        attacker->arrived = false;
        scatterSquadMembers(game.session, *attacker, CosmeticRandom{game.rng});
        return false;
    }

    return turnUnit(attacker, d, false);
}

void startPose(Unit & unit)
{
    constexpr int closeCombatPose = 0x100;
    const auto & times = unit.timing->closeCombat.at(static_cast<size_t>(unit.dugIn)).at(board::heading(unit.position.facing));
    unit.recoil = closeCombatPose + (unit.dugIn ? board::dugIn : 0);
    unit.recoil_time = 2 * (times.total() + (times.count * unit.memberDelays.at(4)));
    unit.recoil_pending = true;
}

} // namespace

/* Wait for both headings, then install two cycles of the leader's attack SET. Squad
   members have independent one-cycle poses. */
void startCloseCombat(BattleGame * game, Unit * left)
{
    MatchState * session = &game->session;
    Battle * battle = session->battle.get();

    if ((static_cast<unsigned>(left->target) >= static_cast<unsigned>(session->count)) ||
        ((session->units.at(left->target).flags & unit_flag::inactive) != 0U))
    {
        battle->phase.rest();
        return;
    }

    Unit * right = &session->units.at(left->target);
    battle->phase.faceEnemy();
    left->flags &= ~unit_flag::acted;
    left->undo.valid = false;
    left->position.facing = board::withHeading(board::charging, board::heading(left->position.facing));
    // Both units must advance their turns, even if the first is still turning.
    const bool leftTurning = faceOpponent(*game, left, right);
    const bool rightTurning = faceOpponent(*game, right, left);

    if (leftTurning || rightTurning)
    {
        return;
    }

    battle->phase.fight();
    battle->marker_time = marker_state::markerAbsent;
    left->position.facing = board::withHeading(board::defending, board::heading(left->position.facing));
    resolveCloseCombat(left, right, Dice{game->rng}, battle->duel);

    if (((battle->duel.front().traits & combat_rules::specialTrait) != 0U) &&
        ((right->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry) &&
        (binary::parity(Dice{game->rng}.roll("start_assault:1")) != 0))
    {
        battle->duel.at(1).score = -defeatScore;
    }
    else
    {
        left->flags &= ~unit_flag::inCloseCombat;
    }

    if (battle->duel.at(1).score != -defeatScore)
    {
        left->movement = left->uses = 0;
    }

    battle->combatant.front() = session->unitIndex(left);
    battle->combatant.at(1) = left->target;

    for (int i = 0; i < 2; i++)
    {
        Unit & unit = session->units.at(battle->combatant.at(i));
        startPose(unit);
        battle->pose_time.at(i) = unit.recoil_time;
    }
}

namespace
{

/* Record a single casualty observation for the entire losing squad. */
bool closeCombatLoss(BattleGame & game, Unit * unit, int margin, unsigned traits)
{
    if ((traits & 2U) != 0U)
    {
        margin += (Dice{game.rng}.roll("assault_loss:1") % board::dieSides) + 1;
    }

    if (combat::absorbDamage(game, unit, margin) && (((traits & 4U) == 0U) || combat::absorbDamage(game, unit, 0)))
    {
        return false;
    }

    Battle * battle = game.session.battle.get();
    const int before = battle->fallen_count;
    combat::impactLoss(game, unit, "assault_loss:1");

    if (battle->fallen_count > before)
    {
        battle->fallen.at(before).closeCombatBurst = true;
    }

    combat::removeAllMembers(game, unit, true);

    return true;
}

void finishCloseCombat(BattleGame & game)
{
    MatchState * session = &game.session;
    Battle * battle = session->battle.get();
    Unit * left = &session->units.at(battle->combatant.front());
    Unit * target = &session->units.at(battle->combatant.at(1));
    game.events(battle_event::UnitActed{.unitIndex = game.session.unitIndex(left), .atTarget = true});

    if (battle->duel.at(1).score != -defeatScore)
    {
        left->engagements++;
        left->flags |= unit_flag::inCloseCombat;
    }

    target->engagements++;
    left->target = -1;
    const int margin = battle->duel.front().score - battle->duel.at(1).score;

    if (margin < 0)
    {
        closeCombatLoss(game, left, -margin, battle->duel.at(1).traits);
    }

    if ((margin > 0) && closeCombatLoss(game, target, margin, battle->duel.front().traits))
    {
        battle->pose_time.at(1) = 0;
        battle->phase.pause(contactDelayMs);
    }
}

} // namespace

/* Only the attacker's callback resolves the duel. A surviving defender can finish before
   or after it. */
void advanceCloseCombat(BattleGame * game, int elapsed)
{
    MatchState * session = &game->session;
    Battle * battle = session->battle.get();

    for (int i = 0; i < 2; i++)
    {
        if (battle->pose_time.at(i) == 0)
        {
            continue;
        }

        Unit * unit = &session->units.at(battle->combatant.at(i));

        if (unit->recoil_pending)
        {
            continue;
        }

        battle->pose_time.at(i) -= elapsed;

        if (battle->pose_time.at(i) > 0)
        {
            continue;
        }

        battle->pose_time.at(i) = 0;

        if (i == 0)
        {
            finishCloseCombat(*game);
        }

        if ((unit->flags & unit_flag::destroyed) == 0U)
        {
            unit->position.facing = board::standing(board::heading(unit->position.facing));
            unit->arrived = false;
            scatterSquadMembers(game->session, *unit, CosmeticRandom{game->rng});
        }
    }

    if ((battle->pose_time.front() == 0) && (battle->pose_time.at(1) == 0) && battle->phase.is(Phase::CloseCombat))
    {
        battle->phase.rest();
        game->events(battle_event::OrdersChanged{});
    }
}
