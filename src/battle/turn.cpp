#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
constexpr int captionBytes = 160;
constexpr int winnerBytes = 32;
constexpr int captionPercent = 85;
constexpr int drawMessage = 10060;
constexpr int victoryMessage = 10059;
constexpr unsigned spent = 0x80U;
constexpr int repairThreshold = 10;
constexpr unsigned firstRepair = 0x8000U;
constexpr unsigned secondRepair = 0x4000U;
constexpr unsigned shieldState = 0x200400U;
constexpr unsigned suppressed = 0x40U;
constexpr unsigned retreating = 0x10U;
constexpr unsigned retreatOrders = 0xc0080U;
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

            const int bucket = static_cast<int>(session->faction.at(unit->side) != 1700);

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
    int * points = (side != 0) ? &session->enemy_points : &session->points;

    for (int i = 0; i < session->count; i++)
    {
        if ((session->units.at(i).side == side) && ((session->units.at(i).flags & unit_flag::inactive) == 0U))
        {
            return *points;
        }
    }

    *points = 0;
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

bool formatVictoryCaption(Game * game,
                          Session * session,
                          std::array<char, turn_rules::captionBytes> & text,
                          std::array<char, turn_rules::winnerBytes> & name)
{
    auto & out = session->caption;
    size_t used = 0;
    size_t line = 0;
    size_t space = 0;

    for (size_t i = 0; text.at(i) != 0; i++)
    {
        if (text.at(i) == '~')
        {
            continue;
        }

        if ((text.at(i) == '%') && (text.at(i + 1) == 's'))
        {
            if (used + strlen(name.data()) >= sizeof session->caption)
            {
                return true;
            }

            memcpy(&out.at(used), name.data(), strlen(name.data()));
            used += strlen(name.data());
            i++;
        }
        else
        {
            if (used + 1 >= sizeof session->caption)
            {
                return true;
            }

            out.at(used++) = text.at(i);
        }

        out.at(used) = 0;

        if (text.at(i) == '\n')
        {
            line = used;
        }

        if (text.at(i) == ' ')
        {
            space = used;
        }

        if ((space > line) &&
            (textWidth(game->font.asFile(), &out.at(line)) > canvas::width * turn_rules::captionPercent / board::percent))
        {
            if (used + 1 >= sizeof session->caption)
            {
                return true;
            }

            memmove(&out.at(space + 1), &out.at(space), used - space + 1);
            out.at(space) = '\n';
            line = space + 1;
            used++;
        }
    }

    if ((used == 0U) || !layoutPrompt(game, out.data()))
    {
        return true;
    }

    game->answers.front().rect.x = game->prompt.x + ((game->prompt.w - game->answers.front().rect.w) / 2);
    game->focus = game->pressed = 0;
    game->screen = Screen::Vanquished;
    return false;
}

/* Victory interrupts scoring before the new round is numbered, allowances refreshed or the
   autosave published. */
bool survivors(Game * game)
{
    Session * session = &game->session;
    checkPlayer(session, 0);
    checkPlayer(session, 1);

    if (((game->shared_turn == 0) && (session->turn != session->owner) && !session->hotseat) ||
        ((session->points != 0) && (session->enemy_points != 0)))
    {
        return true;
    }

    session->review = 1;
    std::array<char, turn_rules::captionBytes> text{};
    std::array<char, turn_rules::winnerBytes> name{};
    const bool draw = (session->points == 0) && (session->enemy_points == 0);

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

        const int winner = session->faction.at((session->points != 0) ? 0 : 1);
        const bool ok = message(resource(res.asFile(), "Strings"), 1013 + winner - 1700, name.data(), sizeof name);
        res = {};

        if (!ok)
        {
            return true;
        }
    }

    return formatVictoryCaption(game, session, text, name);
}

} // namespace

namespace
{

bool hasOrders(const Session & session, int side)
{
    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if ((unit.side == side) && !unit.detached && ((unit.flags & unit_flag::inactive) == 0U) &&
            ((session.detachmentFlags.at(side).at(unit.detachment) & turn_rules::spent) == 0U))
        {
            return true;
        }
    }

    return false;
}

void finishOrders(Session * session, int detachment)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (((detachment < 0) || (detachment == i)) &&
            (((session->turn != 0) ? session->opponent.at(i) : session->local.at(i)) != nullptr))
        {
            session->detachmentFlags.at(session->turn).at(i) |= turn_rules::spent;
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

// A confirmed end-turn prompt finishes the whole side. After committing
// an order in shared mode only that detachment gives up its activation.
bool passActivation(Game * game, Session * session, Battle * battle)
{
    const int other = binary::toggleLowBit(session->turn);

    if (hasOrders(*session, other))
    {
        // Keep the outgoing scores on the field until the handover card.
        battle->displayed_score = {session->points, session->enemy_points};
        session->turn = other;
        battle->pending = field_action::handover;
    }
    else if (hasOrders(*session, session->turn))
    {
        battle->pending = field_action::idle;
        battle->no_selection = true;

        if (session->turn == session->owner)
        {
            cycleUnit(game, -1);
        }
    }
    else
    {
        return false;
    }

    game->screen = Screen::Battle;

    if ((game->options.autosave != 0) && (game->saves != nullptr) && !saveSlot(game, 0, "AUTOSAVE"))
    {
        std::println(stderr, "Could not write activation autosave");
    }

    return true;
}

void changePlayer(Game * game, Session * session, Battle * b)
{
    const bool shared = game->shared_turn != 0;
    const bool committed = shared && (session->action_mode == 1) && (session->count > 0);
    finishOrders(session, committed ? session->units.at(session->selected).detachment : -1);
    // The computer's repeat guard survives the human turn. A stationary
    // unit with the same movement and allowances is held on its next poll.

    if (shared && (session->review == 0) && passActivation(game, session, b))
    {
        return;
    }

    session->turn = shared ? 0 : binary::toggleLowBit(session->turn);

    /* After the result was announced, return to player zero closes the battle before charging
       objectives or refreshing units. */
    if ((session->review != 0) && (session->turn == 0))
    {
        session->review = 2;
        b->pending = field_action::handover;

        if ((game->options.autosave != 0) && (game->saves != nullptr) && !saveSlot(game, 0, "AUTOSAVE"))
        {
            std::println(stderr, "Could not write final battle autosave");
        }

        reviewResult(game);
        return;
    }

    /* The result dialog covers the old panel until the next refresh. */
    b->displayed_score.front() = session->points;
    b->displayed_score.at(1) = session->enemy_points;
    std::array<int, 2> scores = {};
    scoreObjectives(session, scores);
    const int penalty = (session->review != 0) ? 0 : scores.at(static_cast<size_t>(session->faction.at(session->turn) == 1700));
    int * points = (session->turn != 0) ? &session->enemy_points : &session->points;
    *points = *points > penalty ? *points - penalty : 0;

    if (shared)
    {
        const int other = scores.at(static_cast<size_t>(session->faction.at(1) == faction_id::imperial));
        session->enemy_points = std::max(0, session->enemy_points - other);
    }
    /* Keep cycling even when no deployed unit is eligible. A side with zero points but live
       troops still receives its normal handover. */
    b->skipped_opponent = (session->turn != session->owner) && !session->hotseat && (session->review == 0);

    for (int i = 0; b->skipped_opponent && (i < session->count); i++)
    {
        if ((session->units.at(i).side == session->turn) && ((session->units.at(i).flags & unit_flag::inactive) == 0U))
        {
            b->skipped_opponent = false;
        }
    }

    if (survivors(game))
    {
        finishRound(game);
    }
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
        clearMarker(game);
    }

    b->marker_time = marker_state::markerAbsent;

    changePlayer(game, session, b);
}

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
        if (((unit->disabled_slots & turn_rules::firstRepair) != 0U) &&
            ((battleDrawAt(&game->rng, "repair_extended:6") % 3) == 0))
        {
            unit->disabled_slots &= ~turn_rules::firstRepair;
        }

        if (((unit->disabled_slots & turn_rules::secondRepair) != 0U) &&
            ((battleDrawAt(&game->rng, "repair_extended:7") % 3) == 0))
        {
            unit->disabled_slots &= ~turn_rules::secondRepair;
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
        b->review_losses = session->losses.at(selected->side).at(selected->detachment);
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

    for (int side = game->shared_turn != 0 ? 0 : session->turn; side <= (game->shared_turn != 0 ? 1 : session->turn); side++)
    {
        for (int j = 0; j < board::detachmentSlots; j++)
        {
            const DetachmentCard * card = (side != 0) ? session->opponent.at(j) : session->local.at(j);

            if (card == nullptr)
            {
                continue;
            }

            /* Finish detachments without an actionable unit before withdrawals grant temporary
               movement. */
            session->detachmentFlags.at(side).at(j) |= turn_rules::spent;

            if ((session->detachmentFlags.at(side).at(j) & turn_rules::suppressed) != 0U)
            {
                session->losses.at(side).at(j) = 0;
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
    const int reduction = lossPenalty(
        lossPercent(session->losses.at(f->side).at(f->detachment), session->baseline.at(f->side).at(f->detachment)));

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
        session->detachmentFlags.at(f->side).at(f->detachment) &= ~turn_rules::spent;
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

        if ((f->flags & turn_rules::retreating) != 0U)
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
    if ((session->turn == session->owner) && (session->review != 0) && !session->hotseat && !b->skipped_opponent)
    {
        if (b->no_selection || (session->units.at(session->selected).side == session->owner) ||
            (session->restored && (session->enemy_points == 0)))
        {
            session->pointer = turn_rules::blockedPointer;
        }

        b->hide_hint = true;
        b->key_hover = 0;
    }

    game->screen = Screen::Battle;

    /* On return to the outgoing human, start selection from scratch before autosaving. Ending
       the turn then selects the next unit. */
    if (b->skipped_opponent)
    {
        b->pending = field_action::idle;
        cycleUnit(game, -1);
    }

    if ((game->options.autosave != 0) && (game->saves != nullptr) && !saveSlot(game, 0, "AUTOSAVE"))
    {
        std::println(stderr, "Could not write battle autosave");
    }

    if (b->skipped_opponent)
    {
        cycleUnit(game, session->selected);
    }
}

} // namespace

void finishRound(Game * game)
{
    Session * session = &game->session;
    prepareRound(game);
    bool withdrawing = refreshRound(game);

    if (session->battle->skipped_opponent && (session->turn != 0))
    {
        session->turn = 0;
        std::array<int, 2> scores{};
        scoreObjectives(session, scores);
        const int penalty = scores.at(static_cast<size_t>(session->faction.front() == faction_id::imperial));
        session->points = session->points > penalty ? session->points - penalty : 0;

        if (!survivors(game))
        {
            return;
        }

        // The skipped opponent hands back to side zero before autosave.
        prepareRound(game);
        withdrawing = refreshRound(game);
    }

    handOverRound(game, withdrawing);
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
        cycleUnit(game, session.selected);
    }
}

void requestEndTurn(Game * game)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if ((session->turn != session->owner) || (battle->pending != 0))
    {
        return;
    }

    if (session->action_mode == 1)
    {
        endPlayerTurn(game);
    }
    else if (layoutPrompt(game, (battle->no_selection ? battle->spent_question : battle->end_question).data()))
    {
        /* Prompt style 3 registers Right first, but places it on the right. */
        for (int i = 0; i < 2; i++)
        {
            session->battle->arrows.at(i).command = game->answers.at(i).command;
            session->battle->arrows.at(i).rect = game->answers.at(1 - i).rect;
        }

        game->focus = game->pressed = 0;
        game->screen = Screen::EndTurn;
    }
}

void playerDialog(Game * game)
{
    Session * session = &game->session;

    if ((session->review != 0) && (session->turn != session->owner) && !session->hotseat)
    {
        session->battle->pending = field_action::idle;
        return;
    }

    /* NewPlayer's validated format has a single name and round number. */
    const char * format = session->battle->player_format.data();
    const char * round = strstr(format, "%d");
    const auto commander = session->commander.at(session->turn);
    const int written = snprintf(session->caption.data(),
                                 session->caption.size(),
                                 "%s%.*s%d",
                                 commander.data(),
                                 static_cast<int>(round - format - 2),
                                 &session->battle->player_format.at(2),
                                 session->round);

    if (written < 0)
    {
        session->caption.front() = '\0';
    }

    game->pressed = 0;
    game->screen = ((session->hotseat ? session->turn : static_cast<int>(session->turn != session->owner)) != 0)
                       ? Screen::AiTurn
                       : Screen::HumanTurn;
}
