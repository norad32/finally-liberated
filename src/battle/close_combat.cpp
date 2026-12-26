#include "battle/casualties.hpp"
#include "battle/combat_rules.hpp"
#include "battle/damage.hpp"
#include "battle/roll.hpp"
#include "battle/view.hpp"
#include "fl/battle.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include <cstddef>

namespace combat_rules
{

constexpr int defeatScore = 10;
constexpr unsigned inCloseCombat = 0x40000U;
constexpr int contactDelayMs = 330;

} // namespace combat_rules

namespace
{

/* Hidden computer movement snaps both units into place. This scatters a squad again even
   if it already faces its target. */
bool faceOpponent(Game & game, Unit * attacker, const Unit * target)
{
    const Session * session = &game.session;
    const int d = tileDirection(attacker->position.x,
                                attacker->position.y,
                                target->position.x,
                                target->position.y,
                                board::heading(unitFrame(attacker)));

    if ((attacker->disabled_slots & combat_rules::driveDisabled) != 0U)
    {
        return false;
    }

    if (((attacker->flags & combat_rules::retreating) == 0U) &&
        (((session->turn != session->owner) && (game.options.watch_ai == 0)) ||
         ((attacker->flags & binary::bit(session->owner)) == 0U)))
    {
        attacker->position.facing = board::standing(d);
        attacker->arrived = false;
        scatterSquadMembers(attacker, &game.rng);
        return false;
    }

    return turnUnit(attacker, d, false);
}

void startPose(Unit & unit)
{
    constexpr int closeCombatPose = 0x100;
    const auto & poses = unit.art->closeCombat.at(static_cast<size_t>(unit.covered)).at(board::heading(unit.position.facing));
    unit.recoil = closeCombatPose + (unit.covered ? board::covered : 0);
    unit.recoil_time = 0;

    for (int i = 0; (i < board::directions) && (poses.at(i).count != 0); i++)
    {
        unit.recoil_time += 2 * (poses.at(i).duration + unit.rolls.at(4));
    }

    unit.recoil_pending = true;
}

} // namespace

/* Wait for both headings, then install two cycles of the leader's attack SET. Squad
   members have independent one-cycle poses. */
void startCloseCombat(Game * game, Unit * left)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if ((static_cast<unsigned>(left->target) >= static_cast<unsigned>(session->count)) ||
        ((session->units.at(left->target).flags & unit_flag::inactive) != 0U))
    {
        battle->pending = field_action::idle;
        return;
    }

    Unit * right = &session->units.at(left->target);
    battle->pending = field_action::turnToContact;
    left->flags &= ~combat_rules::acted;
    left->undo.valid = false;
    left->position.facing = board::withHeading(board::charging, board::heading(left->position.facing));
    // Both units must advance their turns, even if the first is still turning.
    const bool leftTurning = faceOpponent(*game, left, right);
    const bool rightTurning = faceOpponent(*game, right, left);

    if (leftTurning || rightTurning)
    {
        return;
    }

    battle->pending = field_action::fighting;
    battle->marker_time = marker_state::markerAbsent;
    left->position.facing = board::withHeading(board::defending, board::heading(left->position.facing));
    resolveCloseCombat(left, right, &game->rng, battle->duel);

    if (((battle->duel.front().traits & combat_rules::specialTrait) != 0U) &&
        ((right->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry) &&
        (binary::parity(combat::roll(*game, "start_assault:1")) != 0))
    {
        battle->duel.at(1).score = -combat_rules::defeatScore;
    }
    else
    {
        left->flags &= ~combat_rules::inCloseCombat;
    }

    if (battle->duel.at(1).score != -combat_rules::defeatScore)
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
bool closeCombatLoss(Game & game, Unit * unit, int margin, unsigned traits)
{
    if ((traits & 2U) != 0U)
    {
        margin += (combat::roll(game, "assault_loss:1") % board::dieSides) + 1;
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

    while ((unit->flags & unit_flag::destroyed) == 0U)
    {
        combat::removeMember(game, unit, true);
    }

    return true;
}

void finishCloseCombat(Game & game)
{
    Session * session = &game.session;
    Battle * battle = session->battle.get();
    Unit * left = &session->units.at(battle->combatant.front());
    Unit * target = &session->units.at(battle->combatant.at(1));
    battle_view::follow(&game, left, battle_view::Framing::IncludeTarget);

    if (battle->duel.at(1).score != -combat_rules::defeatScore)
    {
        left->engagements++;
        left->flags |= combat_rules::inCloseCombat;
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
        battle->pending = field_action::pause;
        battle->delay = combat_rules::contactDelayMs;
    }
}

} // namespace

/* Only the attacker's callback resolves the duel. A surviving defender can finish before
   or after it. */
void advanceCloseCombat(Game * game, int elapsed)
{
    Session * session = &game->session;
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
            scatterSquadMembers(unit, &game->rng);
        }
    }

    if ((battle->pose_time.front() == 0) && (battle->pose_time.at(1) == 0) && (battle->pending == field_action::fighting))
    {
        battle->pending = field_action::idle;
        battle->refresh_hint = true;
    }
}
