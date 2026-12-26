#include "battle/turn.hpp"
#include "battle/view.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <print>
#include <span>

namespace turn_rules
{

constexpr int initialDistance = 6;
constexpr int objectiveRadius = 5;
constexpr int objectivePoints = 25;
constexpr unsigned snapFireMask = 0xf0ffU;
constexpr unsigned twoFourthShots = 0x2000U;
constexpr unsigned twoSecondShots = 0x20U;
constexpr int drawMessage = 10060;
constexpr int victoryMessage = 10059;
constexpr int repairThreshold = 10;
constexpr unsigned shieldState = unit_flag::destroyed | unit_flag::shielded;
constexpr unsigned retreatOrders = unit_flag::withdrawing | unit_flag::inCloseCombat | unit_flag::cargo;
constexpr int effectOffsetMs = 751;
constexpr int blockedPointer = 8;

} // namespace turn_rules

/* A tie at the closest distance neutralizes the marker. With no eligible unit in range the
   last owner keeps scoring. */
void scoreObjectives(Session * session, std::array<int, 2> & scores)
{
    const Region * region = battleRegion(session);

    for (unsigned i = 0; i < region->objective_count; i++)
    {
        int nearest = turn_rules::initialDistance;
        int owner = session->objective_owner.at(i);

        for (int j = 0; j < session->count; j++)
        {
            const Unit * unit = &session->units.at(j);

            if ((unit->flags & unit_flag::inactive) != 0U)
            {
                continue;
            }

            const int distance = staggeredDistance(static_cast<int32_t>(region->objectives.at(i).front()),
                                                   static_cast<int32_t>(region->objectives.at(i).at(1)),
                                                   unit->position.x,
                                                   unit->position.y);

            if (distance > turn_rules::objectiveRadius)
            {
                continue;
            }

            const int bucket = static_cast<int>(session->armies.at(unit->side).faction != faction_id::imperial);

            if (distance < nearest)
            {
                nearest = distance;
                owner = bucket;
            }
            else if ((distance == nearest) && (owner != bucket))
            {
                owner = -1;
            }
        }

        if (session->battle && (session->objective_owner.at(i) != owner))
        {
            session->battle->objective_frame.at(i) = 0;
            session->battle->objective_delay.at(i) = 0;
        }

        session->objective_owner.at(i) = owner;

        if (owner >= 0)
        {
            scores.at(owner) += turn_rules::objectivePoints;
        }
    }
}

int checkPlayer(Session * session, int side)
{
    int & points = session->armies.at(side).points;

    for (int i = 0; i < session->count; i++)
    {
        if ((session->units.at(i).side == side) && ((session->units.at(i).flags & unit_flag::inactive) == 0U))
        {
            return points;
        }
    }

    points = 0;
    return 0;
}

namespace
{

void finishUses(Unit * unit)
{
    int snapFireShots = binary::masked(unit->uses, turn_rules::snapFireMask);

    if (binary::masked(snapFireShots, turn_rules::twoFourthShots) != 0)
    {
        snapFireShots -= weapon_bank::cost(3);
    }

    if (binary::masked(snapFireShots, turn_rules::twoSecondShots) != 0)
    {
        snapFireShots -= weapon_bank::cost(1);
    }

    if (binary::masked(snapFireShots, 2U) != 0)
    {
        snapFireShots--;
    }

    unit->snapFireShots = snapFireShots;
}

/* Victory interrupts scoring before the new round is numbered, allowances refreshed or the
   autosave published. */
bool survivors(Game * game)
{
    Session * session = &game->session;
    for (int side = 0; side < session->army_count; side++)
    {
        checkPlayer(session, side);
    }

    if (((game->shared_turn == 0) && !isHuman(*session, session->turn)) || isContested(*session))
    {
        return true;
    }

    session->review = 1;
    battle_view::VictoryText text{};
    battle_view::WinnerName name{};
    const auto * const winner = std::ranges::find_if(session->armies, [](const Army & army) { return army.points != 0; });
    const bool draw = winner == session->armies.end();

    if (!message(resource(session->messages.asFile(), "MouseMess"),
                 draw ? turn_rules::drawMessage : turn_rules::victoryMessage,
                 text.data(),
                 sizeof text))
    {
        return true;
    }

    if (!draw)
    {
        Asset res;

        if (!readAsset(game->root, "globstr.res", &res))
        {
            return true;
        }

        const bool ok =
            message(resource(res.asFile(), "Strings"), 1013 + winner->faction - faction_id::imperial, name.data(), sizeof name);
        res = {};

        if (!ok)
        {
            return true;
        }
    }

    return !battle_view::showVictory(game, text, name);
}

} // namespace

/* Cycle in roster order, skipping passengers, parked or spent units. On a restored null
   selection the search starts at the head. */
int eligibleUnit(const Session * session, int previous, bool shared)
{
    int i = previous;

    for (int n = 0; n < session->count; n++)
    {
        i = (i + 1) % session->count;
        const Unit * unit = &session->units.at(i);

        if (shared &&
            (((session->armies.at(unit->side).detachmentFlags.at(unit->detachment) & detachment_flag::spent) != 0U) ||
             ((session->action_mode == 1) && (previous >= 0) && (unit->detachment != session->units.at(previous).detachment))))
        {
            continue;
        }

        if ((unit->side == session->owner) && ((unit->flags & (unit_flag::inactive | unit_flag::cargo)) == 0U) &&
            ((unit->movement != 0) || (unit->uses != 0)))
        {
            return i;
        }
    }

    return -1;
}

namespace
{

bool hasOrders(const Session & session, int side)
{
    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if ((unit.side == side) && !unit.detached && ((unit.flags & unit_flag::inactive) == 0U) &&
            ((session.armies.at(side).detachmentFlags.at(unit.detachment) & detachment_flag::spent) == 0U))
        {
            return true;
        }
    }

    return false;
}

void rememberScores(Session & session)
{
    std::ranges::transform(session.armies, session.battle->displayed_score.begin(), &Army::points);
}

// An army pays for the objectives that its enemies hold.
void chargeObjectives(Army & army, const std::array<int, 2> & scores)
{
    army.points = std::max(0, army.points - scores.at(army.faction == faction_id::imperial ? 1 : 0));
}

void finishOrders(Session * session, int detachment)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (((detachment < 0) || (detachment == i)) && (session->armies.at(session->turn).cards.at(i) != nullptr))
        {
            session->armies.at(session->turn).detachmentFlags.at(i) |= detachment_flag::spent;
        }
    }

    for (int i = 0; i < session->count; i++)
    {
        Unit * f = &session->units.at(i);
        f->undo.valid = false;

        if ((f->side != session->turn) || f->detached || ((detachment >= 0) && (f->detachment != detachment)))
        {
            continue;
        }

        finishUses(f);
    }

    session->action_mode = 0;
}

} // namespace

/* Field overload uses the outgoing round number. Regeneration rolls once per initially
   depleted shield, even after a successful roll. */
void combat_effects::repairExtended(Game * game, Unit * unit)
{
    const int mode = unit->unitType->shield_mode;

    if ((mode == 4) && (unit->shields_down < unit->capacity))
    {
        int total = 0;

        for (int i = 0; i < game->session.round; i++)
        {
            total += 1 + (battleDrawAt(&game->rng, "repair_extended:1") % board::dieSides);
        }

        if (total >= turn_rules::repairThreshold)
        {
            const int failure = battleDrawAt(&game->rng, "repair_extended:3") % 3;

            if (failure != 0)
            {
                unit->shields_down = unit->capacity;
            }

            if (failure == 2)
            {
                unit->damage = 1 + (battleDrawAt(&game->rng, "repair_extended:2") % 3);
            }
        }
    }

    if (mode == 1)
    {
        for (int i = unit->shields_down; i > 0; i--)
        {
            if ((battleDrawAt(&game->rng, "repair_extended:4") % 3) == 0)
            {
                unit->shields_down--;
            }
        }
    }

    /* The per-mount loop in the reference starts with a zero bit mask. */
    if (unit->marked_slots != unit->disabled_slots)
    {
        if (((unit->disabled_slots & drive_flag::destroyed) != 0U) &&
            ((battleDrawAt(&game->rng, "repair_extended:6") % 3) == 0))
        {
            unit->disabled_slots &= ~drive_flag::destroyed;
        }

        if (((unit->disabled_slots & drive_flag::damaged) != 0U) && ((battleDrawAt(&game->rng, "repair_extended:7") % 3) == 0))
        {
            unit->disabled_slots &= ~drive_flag::damaged;
        }
    }
}

namespace
{

void prepareRound(Game * game)
{
    Session * session = &game->session;
    Battle * b = session->battle.get();

    /* Dismissing the scoring prompt restores the allowances shown before recovery and panel
       refresh. */
    if ((session->review != 0) && !b->no_selection)
    {
        const Unit * selected = &session->units.at(session->selected);
        b->review_movement = selected->movement;
        b->review_uses = selected->uses;
        b->review_losses = session->armies.at(selected->side).losses.at(selected->detachment);
    }

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if (((game->shared_turn != 0) || (unit->side == session->turn)) &&
            ((unit->flags & turn_rules::shieldState) == unit_flag::shielded))
        {
            combat_effects::repairExtended(game, unit);
        }
    }

    for (int side = 0; side < session->army_count; side++)
    {
        if ((game->shared_turn == 0) && (side != session->turn))
        {
            continue;
        }

        for (int j = 0; j < board::detachmentSlots; j++)
        {
            const DetachmentCard * card = session->armies.at(side).cards.at(j);

            if (card == nullptr)
            {
                continue;
            }

            /* Finish detachments without an actionable unit before withdrawals grant temporary
               movement. */
            session->armies.at(side).detachmentFlags.at(j) |= detachment_flag::spent;

            if ((session->armies.at(side).detachmentFlags.at(j) & detachment_flag::empty) != 0U)
            {
                session->armies.at(side).losses.at(j) = 0;
                continue;
            }

            checkSuppression(game, side, j);
        }
    }

    if (session->turn == 0)
    {
        session->round++;
    }
}

void applyLossPenalty(Session * session, Unit * f)
{
    constexpr int percent = 100;
    constexpr std::array suppressionBanks = {1U, 0x10U, 0x1000U};
    const int reduction = lossPenalty(lossPercent(session->armies.at(f->side).losses.at(f->detachment),
                                                  session->armies.at(f->side).baseline.at(f->detachment)));

    if (reduction != 0)
    {
        for (const unsigned bit : suppressionBanks)
        {
            if ((static_cast<unsigned>(f->uses) & (2 * bit)) != 0U)
            {
                f->uses -= static_cast<int>(bit);
            }
        }

        f->movement = (percent - reduction) * f->movement / percent;
    }

    if ((f->movement != 0) || (f->uses != 0))
    {
        session->armies.at(f->side).detachmentFlags.at(f->detachment) &= ~detachment_flag::spent;
    }
}

bool refreshRound(Game * game)
{
    Session * session = &game->session;
    bool withdrawing = false;

    for (int i = 0; i < session->count; i++)
    {
        Unit * f = &session->units.at(i);

        if (((game->shared_turn == 0) && (f->side != session->turn)) || f->detached)
        {
            continue;
        }

        if (f->digging)
        {
            f->digging = false;
            f->covered = true;
            scatterSquadMembers(f, &game->rng);
        }

        refreshAllowance(f, session->round, &game->rng);

        if ((f->unitType->flags & unit_type_flag::transport) != 0U)
        {
            for (int j = 0; j < session->count; j++)
            {
                if (session->units.at(j).transportId == f->id)
                {
                    session->units.at(j).transportMovementBudget = static_cast<int16_t>(f->movement);
                }
            }
        }

        if ((f->flags & unit_flag::retreating) != 0U)
        {
            f->uses = f->movement = f->snapFireShots = 0;
            f->flags |= turn_rules::retreatOrders;

            if ((f->flags & unit_flag::embarked) == 0U)
            {
                withdrawing = true;
            }

            continue;
        }

        applyLossPenalty(session, f);
    }

    return withdrawing;
}

} // namespace

int combat_effects::armFields(Battle & battle, int turn, bool shared)
{
    int ready = 0;

    for (auto & field : std::span{battle.pulses}.first(battle.pulse_count))
    {
        if ((shared || (field.owner == turn)) && (field.phase >= PulsePhase::Settling))
        {
            field.phase = PulsePhase::Armed;
            ready++;
        }
    }

    return ready;
}

namespace
{

void autosave(Game * game)
{
    if ((game->options.autosave != 0) && (game->saves != nullptr) && !saveSlot(game, 0, "AUTOSAVE"))
    {
        std::println(stderr, "Could not write autosave");
    }
}

void handOverRound(Game * game, bool withdrawing)
{
    Session * session = &game->session;
    Battle * b = session->battle.get();
    b->pending = withdrawing ? field_action::withdraw : field_action::handover;

    if (combat_effects::armFields(*b, session->turn, game->shared_turn != 0) != 0)
    {
        b->pending = field_action::turnEffects;
        b->last_effect = game->now - turn_rules::effectOffsetMs;
        b->withdraw_after_effects = withdrawing;
    }

    if (b->pending == field_action::withdraw)
    {
        b->no_selection = true;
    }

    /* Only the incoming local player gets a map cursor on review.
       Handing the empty field to the computer retains the button arrow. */
    if ((session->turn == session->owner) && (session->review != 0) && !isHotseat(*session) && !b->skippedOpponents)
    {
        if (b->no_selection || (session->units.at(session->selected).side == session->owner) ||
            (session->restored && (session->armies.at(1).points == 0)))
        {
            session->pointer = turn_rules::blockedPointer;
        }

        b->hide_hint = true;
        b->key_hover = 0;
    }

    game->screen = Screen::Battle;

    /* On return to the outgoing human, start selection from scratch before autosaving. Ending
       the turn then selects the next unit. */
    const bool cycle = b->skippedOpponents && (session->turn == session->owner);

    if (b->skippedOpponents)
    {
        b->pending = field_action::idle;
    }

    if (cycle)
    {
        battle_view::cycleSelection(game, -1);
    }

    autosave(game);

    if (cycle)
    {
        battle_view::cycleSelection(game, session->selected);
    }
}

} // namespace

void finishRound(Game * game)
{
    Session & session = game->session;
    prepareRound(game);
    const bool withdrawing = refreshRound(game);

    // Alternating activations start with the first army that can act.
    for (int side = 0; (game->shared_turn != 0) && (session.review == 0) && (side < session.army_count); side++)
    {
        if (hasOrders(session, side))
        {
            session.turn = side;
            break;
        }
    }

    handOverRound(game, withdrawing);
}

namespace
{

// Alternating activations: the next army with a detachment left moves. False ends the round.
bool passActivation(Game * game, Session * session, Battle * battle)
{
    int next = nextArmy(*session, session->turn);

    while ((next != session->turn) && !hasOrders(*session, next))
    {
        next = nextArmy(*session, next);
    }

    if (next != session->turn)
    {
        // Keep the outgoing scores on the field until the handover card.
        rememberScores(*session);
        session->turn = next;
        battle->pending = field_action::handover;
    }
    else if (hasOrders(*session, session->turn))
    {
        battle->pending = field_action::idle;
        battle->no_selection = true;

        if (session->turn == session->owner)
        {
            battle_view::cycleSelection(game, -1);
        }
    }
    else
    {
        return false;
    }

    game->screen = Screen::Battle;

    autosave(game);

    return true;
}

bool hasUnits(const Session & session, int side)
{
    return std::ranges::any_of(std::span{session.units}.first(static_cast<size_t>(session.count)),
                               [side](const Unit & unit)
                               { return (unit.side == side) && ((unit.flags & unit_flag::inactive) == 0U); });
}

// False while the victory prompt is open. Closing it finishes the round.
bool scoreTurn(Game * game)
{
    Session * session = &game->session;
    // The result dialog covers the old panel until the next refresh.
    rememberScores(*session);
    std::array<int, 2> scores = {};
    scoreObjectives(session, scores);

    for (int side = 0; (session->review == 0) && (side < session->army_count); side++)
    {
        if ((game->shared_turn != 0) || (side == session->turn))
        {
            chargeObjectives(session->armies.at(side), scores);
        }
    }

    return survivors(game);
}

void closeReview(Game * game)
{
    game->session.review = 2;
    game->session.battle->pending = field_action::handover;

    autosave(game);

    battle_view::review(game);
}

void changePlayer(Game * game, Session * session, Battle * b)
{
    const bool shared = game->shared_turn != 0;
    const bool committed = shared && (session->action_mode == 1) && (session->count > 0);
    const int outgoing = session->turn;
    b->outgoing = outgoing;
    finishOrders(session, committed ? session->units.at(session->selected).detachment : -1);
    // The computer's repeat guard survives the human turn. A stationary
    // unit with the same movement and allowances is held on its next poll.

    if (shared && (session->review == 0) && passActivation(game, session, b))
    {
        return;
    }

    for (;;)
    {
        session->turn = shared ? 0 : nextArmy(*session, session->turn);

        // Once the result is known, the battle closes on the first army's turn.
        if ((session->review != 0) && (session->turn == 0))
        {
            closeReview(game);
            return;
        }

        b->skippedOpponents = !shared && (session->turn == outgoing);

        if (!scoreTurn(game))
        {
            return;
        }

        // An army without units still pays for objectives and starts a round, but can't play it.
        if (shared || (session->review != 0) || hasUnits(*session, session->turn))
        {
            break;
        }

        prepareRound(game);
        refreshRound(game);
    }

    finishRound(game);
}

} // namespace

/* The phase and incoming allowances change before autosave, independently
   of which human owns the display. */
void advancePlayer(Game * game)
{
    Session * session = &game->session;
    Battle * b = session->battle.get();
    b->strikeUsed = false;

    if ((session->turn == session->owner) && !b->no_selection)
    {
        b->local_direction = board::heading(session->units.at(session->selected).position.facing);
        const Unit * unit = &session->units.at(session->selected);

        if (unit->route.turning && (unit->route.count != 0) && !unit->route.active && unit->undo.valid)
        {
            b->local_direction = b->panel_direction;
        }

        b->local_undo = session->units.at(session->selected).undo.valid;
    }

    if ((session->turn == session->owner) && !b->no_selection && (b->marker_time >= 0))
    {
        battle_view::clearSelectionMarker(game);
    }

    b->marker_time = marker_state::markerAbsent;

    changePlayer(game, session, b);
}

void endPlayerTurn(Game * game)
{
    advancePlayer(game);

    // End Turn cycles after the autosave, even if a new round opens
    // with a handover card for the same viewer.
    const auto & session = game->session;

    if ((game->shared_turn != 0) && (game->screen == Screen::Battle) && (session.turn == session.owner) &&
        !session.battle->no_selection &&
        ((session.battle->pending == field_action::idle) || (session.battle->pending == field_action::handover)))
    {
        battle_view::cycleSelection(game, session.selected);
    }
}

void requestEndTurn(Game * game)
{
    const Session * session = &game->session;
    const Battle * battle = session->battle.get();

    if ((session->turn != session->owner) || (battle->pending != 0))
    {
        return;
    }

    if (session->action_mode == 1)
    {
        endPlayerTurn(game);
    }
    else
    {
        battle_view::confirmEndTurn(game);
    }
}

void playerDialog(Game * game)
{
    Session * session = &game->session;

    if ((session->review != 0) && !isHuman(*session, session->turn))
    {
        session->battle->pending = field_action::idle;
        return;
    }

    battle_view::announcePlayer(game);
}
