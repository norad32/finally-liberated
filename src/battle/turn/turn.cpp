#include "battle/turn/turn.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/morale.hpp"
#include "battle/turn/selection.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace
{

constexpr int initialDistance = 6;
constexpr int objectiveRadius = 5;
constexpr int objectivePoints = 25;
constexpr unsigned snapFireMask = 0xf0ffU;
constexpr unsigned twoFourthShots = 0x2000U;
constexpr unsigned twoSecondShots = 0x20U;
constexpr int repairThreshold = 10;
constexpr unsigned shieldState = unit_flag::destroyed | unit_flag::shielded;
constexpr unsigned retreatOrders = unit_flag::withdrawing | unit_flag::inCloseCombat | unit_flag::noOrders;
constexpr int effectOffsetMs = 751;

} // namespace

/* A tie at the closest distance neutralizes the marker. With no eligible unit in range the
   last owner keeps scoring. */
void scoreObjectives(Battlefield & battlefield, std::array<int, 2> & scores)
{
    const Region * region = battleRegion(battlefield);

    for (unsigned i = 0; i < region->objectiveCount; i++)
    {
        int nearest = initialDistance;
        int owner = battlefield.objectiveOwner.at(i);

        for (const Unit & unit : battlefield.allUnits())
        {
            if (!unit.isActive())
            {
                continue;
            }

            const int distance = staggeredDistance(static_cast<int32_t>(region->objectives.at(i).front()),
                                                   static_cast<int32_t>(region->objectives.at(i).at(1)),
                                                   unit.position.x,
                                                   unit.position.y);

            if (distance > objectiveRadius)
            {
                continue;
            }

            const int bucket = static_cast<int>(battlefield.armies.at(unit.side).faction != faction_id::imperial);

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

        battlefield.objectiveOwner.at(i) = owner;

        if (owner >= 0)
        {
            scores.at(owner) += objectivePoints;
        }
    }
}

void clearDefeatedArmy(Battlefield & battlefield, int side)
{
    int & points = battlefield.armies.at(side).points;

    for (int i = 0; i < battlefield.count; i++)
    {
        if ((battlefield.units.at(i).side == side) && battlefield.units.at(i).isActive())
        {
            return;
        }
    }

    points = 0;
}

namespace
{

void finishUses(Unit & unit)
{
    int snapFireShots = binary::masked(unit.uses, snapFireMask);

    if (binary::masked(snapFireShots, twoFourthShots) != 0)
    {
        snapFireShots -= weapon_bank::cost(3);
    }

    if (binary::masked(snapFireShots, twoSecondShots) != 0)
    {
        snapFireShots -= weapon_bank::cost(1);
    }

    if (binary::masked(snapFireShots, 2U) != 0)
    {
        snapFireShots--;
    }

    unit.snapFireShots = snapFireShots;
}

// During a turn of the AI, the battle goes on until a human's turn starts.
bool isBattleOver(const BattleGame & game)
{
    const Battlefield & battlefield = game.battlefield;
    const bool human = std::ranges::any_of(battlefield.armies, &Army::human);
    return ((game.sharedTurn != 0) || !human || isHuman(battlefield, battlefield.turn)) && !isContested(battlefield);
}

} // namespace

/* Cycle in roster order, skipping passengers, parked or spent units. On a restored null
   selection the search starts at the head. */
int eligibleUnit(const Battlefield & battlefield, int previous, bool shared)
{
    int i = previous;

    for (int n = 0; n < battlefield.count; n++)
    {
        i = (i + 1) % battlefield.count;
        const Unit & unit = battlefield.units.at(i);

        if (shared &&
            (((battlefield.armies.at(unit.side).detachmentFlags.at(unit.detachment) & detachment_flag::spent) != 0U) ||
             ((battlefield.actionMode == 1) && (previous >= 0) &&
              (unit.detachment != battlefield.units.at(previous).detachment))))
        {
            continue;
        }

        if ((unit.side == battlefield.viewer) && ((unit.flags & (unit_flag::inactive | unit_flag::noOrders)) == 0U) &&
            ((unit.movement != 0) || (unit.uses != 0)))
        {
            return i;
        }
    }

    return -1;
}

namespace
{

bool hasOrders(const Battlefield & battlefield, int side)
{
    const auto & flags = battlefield.armies.at(side).detachmentFlags;
    return std::ranges::any_of(battlefield.allUnits(),
                               [&flags, side](const Unit & unit)
                               {
                                   return (unit.side == side) && !unit.detached && unit.isActive() &&
                                          ((flags.at(unit.detachment) & detachment_flag::spent) == 0U);
                               });
}

// An army pays for the objectives that its enemies hold.
void chargeObjectives(Army & army, const std::array<int, 2> & scores)
{
    army.points = std::max(0, army.points - scores.at(army.faction == faction_id::imperial ? 1 : 0));
}

void finishOrders(Battlefield & battlefield, int detachment)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (((detachment < 0) || (detachment == i)) && (battlefield.armies.at(battlefield.turn).cards.at(i) != nullptr))
        {
            battlefield.armies.at(battlefield.turn).detachmentFlags.at(i) |= detachment_flag::spent;
        }
    }

    for (Unit & f : battlefield.allUnits())
    {
        f.undo.valid = false;

        if ((f.side != battlefield.turn) || f.detached || ((detachment >= 0) && (f.detachment != detachment)))
        {
            continue;
        }

        finishUses(f);
    }

    battlefield.actionMode = 0;
}

} // namespace

/* Field overload uses the outgoing round number. Regeneration rolls once per initially
   depleted shield, even after a successful roll. */
void repairExtended(BattleGame & game, Unit & unit)
{
    const Dice dice{game.rng};
    const int mode = unit.unitType->shield_mode;

    if ((mode == 4) && (unit.shieldsDown < unit.capacity))
    {
        int total = 0;

        for (int i = 0; i < game.battlefield.round; i++)
        {
            total += 1 + (dice.roll("repair_extended:1") % board::dieSides);
        }

        if (total >= repairThreshold)
        {
            const int failure = dice.roll("repair_extended:3") % 3;

            if (failure != 0)
            {
                unit.shieldsDown = unit.capacity;
            }

            if (failure == 2)
            {
                unit.damage = 1 + (dice.roll("repair_extended:2") % 3);
            }
        }
    }

    if (mode == 1)
    {
        for (int i = unit.shieldsDown; i > 0; i--)
        {
            if ((dice.roll("repair_extended:4") % 3) == 0)
            {
                unit.shieldsDown--;
            }
        }
    }

    /* The per-mount loop in the reference starts with a zero bit mask. */
    if (unit.markedSlots != unit.disabledSlots)
    {
        if (((unit.disabledSlots & drive_flag::destroyed) != 0U) && ((dice.roll("repair_extended:6") % 3) == 0))
        {
            unit.disabledSlots &= ~drive_flag::destroyed;
        }

        if (((unit.disabledSlots & drive_flag::damaged) != 0U) && ((dice.roll("repair_extended:7") % 3) == 0))
        {
            unit.disabledSlots &= ~drive_flag::damaged;
        }
    }
}

namespace
{

void prepareRound(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    /* Dismissing the scoring prompt restores the allowances shown before recovery and panel
       refresh. */
    if ((battlefield.review != 0) && !battle->noSelection)
    {
        const Unit & selected = battlefield.units.at(battlefield.selected);
        battle->reviewMovement = selected.movement;
        battle->reviewUses = selected.uses;
        battle->reviewLosses = battlefield.armies.at(selected.side).losses.at(selected.detachment);
    }

    for (Unit & unit : battlefield.allUnits())
    {
        if (((game.sharedTurn != 0) || (unit.side == battlefield.turn)) && ((unit.flags & shieldState) == unit_flag::shielded))
        {
            repairExtended(game, unit);
        }
    }

    for (int side = 0; side < battlefield.armyCount; side++)
    {
        if ((game.sharedTurn == 0) && (side != battlefield.turn))
        {
            continue;
        }

        for (int j = 0; j < board::detachmentSlots; j++)
        {
            const DetachmentCard * card = battlefield.armies.at(side).cards.at(j);

            if (card == nullptr)
            {
                continue;
            }

            /* Finish detachments without an actionable unit before withdrawals grant temporary
               movement. */
            battlefield.armies.at(side).detachmentFlags.at(j) |= detachment_flag::spent;

            if ((battlefield.armies.at(side).detachmentFlags.at(j) & detachment_flag::empty) != 0U)
            {
                battlefield.armies.at(side).losses.at(j) = 0;
                continue;
            }

            checkSuppression(battlefield, Dice{game.rng}, side, j);
        }
    }

    if (battlefield.turn == 0)
    {
        battlefield.round++;
    }
}

void applyLossPenalty(Battlefield & battlefield, Unit & unit)
{
    constexpr int percent = 100;
    constexpr std::array suppressionBanks = {1U, 0x10U, 0x1000U};
    const int reduction = lossPenalty(lossPercent(battlefield.armies.at(unit.side).losses.at(unit.detachment),
                                                  battlefield.armies.at(unit.side).baseline.at(unit.detachment)));

    if (reduction != 0)
    {
        for (const unsigned bit : suppressionBanks)
        {
            if ((static_cast<unsigned>(unit.uses) & (2 * bit)) != 0U)
            {
                unit.uses -= static_cast<int>(bit);
            }
        }

        unit.movement = (percent - reduction) * unit.movement / percent;
    }

    if ((unit.movement != 0) || (unit.uses != 0))
    {
        battlefield.armies.at(unit.side).detachmentFlags.at(unit.detachment) &= ~detachment_flag::spent;
    }
}

bool refreshRound(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    bool withdrawing = false;

    for (Unit & f : battlefield.allUnits())
    {
        if (((game.sharedTurn == 0) && (f.side != battlefield.turn)) || f.detached)
        {
            continue;
        }

        if (f.digging)
        {
            f.digging = false;
            f.dugIn = true;
            scatterSquadMembers(game.battlefield, f, CosmeticRandom{game.rng});
        }

        refreshAllowance(f, battlefield.round, Dice{game.rng});

        if ((f.unitType->flags & unit_type_flag::transport) != 0U)
        {
            for (int j = 0; j < battlefield.count; j++)
            {
                if (battlefield.units.at(j).transportId == f.id)
                {
                    battlefield.units.at(j).transportMovementBudget = static_cast<int16_t>(f.movement);
                }
            }
        }

        if ((f.flags & unit_flag::retreating) != 0U)
        {
            f.uses = f.movement = f.snapFireShots = 0;
            f.flags |= retreatOrders;

            if ((f.flags & unit_flag::embarked) == 0U)
            {
                withdrawing = true;
            }

            continue;
        }

        applyLossPenalty(battlefield, f);
    }

    return withdrawing;
}

} // namespace

int armPulses(Battle & battle, int turn, bool shared)
{
    int ready = 0;

    for (auto & field : std::span{battle.pulses}.first(battle.pulseCount))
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

void handOverRound(BattleGame & game, bool withdrawing)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if (withdrawing)
    {
        battle->phase.withdraw();
    }
    else
    {
        battle->phase.handOver();
    }

    if (armPulses(*battle, battlefield.turn, game.sharedTurn != 0) != 0)
    {
        battle->phase.activatePulses(withdrawing);
        battle->lastEffect = battle->animation.start() - effectOffsetMs;
    }

    if (battle->phase.is(Phase::Withdrawing))
    {
        battle->noSelection = true;
    }

    /* Only the incoming local player gets a map cursor on review.
       Handing the empty field to the AI retains the button arrow. */
    if ((battlefield.turn == battlefield.viewer) && (battlefield.review != 0) && !isHotseat(battlefield) &&
        !battle->skippedOpponents)
    {
        const bool blocked = battle->noSelection || (battlefield.units.at(battlefield.selected).side == battlefield.viewer) ||
                             (battlefield.restored && (battlefield.armies.at(1).points == 0));
        game.events(battle_event::RoundStarted{.blocked = blocked});
    }

    game.events(battle_event::TurnPassed{});

    /* On return to the outgoing human, start selection from scratch before autosaving. Ending
       the turn then selects the next unit. */
    const bool cycle = battle->skippedOpponents && (battlefield.turn == battlefield.viewer);

    if (battle->skippedOpponents)
    {
        battle->phase.rest();
    }

    if (cycle)
    {
        cycleUnit(game, -1);
    }

    game.events(battle_event::AutosaveDue{});

    if (cycle)
    {
        cycleUnit(game, battlefield.selected);
    }
}

} // namespace

void finishRound(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    battlefield.battle->awaitingAnswer = false;
    prepareRound(game);
    const bool withdrawing = refreshRound(game);

    // Alternating activations start with the first army that can act.
    for (int side = 0; (game.sharedTurn != 0) && (battlefield.review == 0) && (side < battlefield.armyCount); side++)
    {
        if (hasOrders(battlefield, side))
        {
            battlefield.turn = side;
            break;
        }
    }

    handOverRound(game, withdrawing);
}

namespace
{

// Alternating activations: the next army with a detachment left moves. False ends the round.
bool passActivation(BattleGame & game, Battlefield & battlefield, Battle & battle)
{
    int next = nextArmy(battlefield, battlefield.turn);

    while ((next != battlefield.turn) && !hasOrders(battlefield, next))
    {
        next = nextArmy(battlefield, next);
    }

    if (next != battlefield.turn)
    {
        // Keep the outgoing scores on the field until the handover card.
        game.events(battle_event::ScoresSettled{});
        battlefield.turn = next;
        battle.phase.handOver();
    }
    else if (hasOrders(battlefield, battlefield.turn))
    {
        battle.phase.rest();
        battle.noSelection = true;

        if (battlefield.turn == battlefield.viewer)
        {
            cycleUnit(game, -1);
        }
    }
    else
    {
        return false;
    }

    game.events(battle_event::TurnPassed{});

    game.events(battle_event::AutosaveDue{});

    return true;
}

bool hasUnits(const Battlefield & battlefield, int side)
{
    return std::ranges::any_of(battlefield.allUnits(),
                               [side](const Unit & unit) { return (unit.side == side) && unit.isActive(); });
}

// False while the victory prompt is open. Closing it finishes the round.
bool scoreTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    // The result dialog covers the old panel until the next refresh.
    game.events(battle_event::ScoresSettled{});
    std::array<int, 2> scores = {};
    const auto owners = battlefield.objectiveOwner;
    scoreObjectives(battlefield, scores);

    for (size_t i = 0; i < owners.size(); i++)
    {
        if (owners.at(i) != battlefield.objectiveOwner.at(i))
        {
            game.events(battle_event::ObjectiveTaken{.objective = static_cast<int>(i)});
        }
    }

    for (int side = 0; (battlefield.review == 0) && (side < battlefield.armyCount); side++)
    {
        if ((game.sharedTurn != 0) || (side == battlefield.turn))
        {
            chargeObjectives(battlefield.armies.at(side), scores);
        }
    }

    for (int side = 0; side < battlefield.armyCount; side++)
    {
        clearDefeatedArmy(battlefield, side);
    }

    if (!isBattleOver(game))
    {
        return true;
    }

    /* Victory interrupts scoring before the new round is numbered, allowances refreshed or the
       autosave published. */
    battlefield.review = 1;
    const auto * const winner = std::ranges::find_if(battlefield.armies, [](const Army & army) { return army.points != 0; });
    const auto side = static_cast<int>(winner - battlefield.armies.begin());
    battlefield.battle->awaitingAnswer = false;
    game.events(battle_event::BattleDecided{.winner = winner == battlefield.armies.end() ? std::nullopt : std::optional{side}});
    return !battlefield.battle->awaitingAnswer;
}

void closeReview(BattleGame & game)
{
    game.battlefield.review = 2;
    game.battlefield.battle->phase.handOver();

    game.events(battle_event::AutosaveDue{});

    game.events(battle_event::ReviewEnded{});
}

void startNextTurn(BattleGame & game, Battlefield & battlefield, Battle & battle)
{
    const bool shared = game.sharedTurn != 0;
    const bool committed = shared && (battlefield.actionMode == 1) && (battlefield.count > 0);
    const int outgoing = battlefield.turn;
    battle.outgoing = outgoing;
    finishOrders(battlefield, committed ? battlefield.units.at(battlefield.selected).detachment : -1);
    // The AI's repeat guard survives the human turn. A stationary
    // unit with the same movement and allowances is held on its next poll.

    if (shared && (battlefield.review == 0) && passActivation(game, battlefield, battle))
    {
        return;
    }

    for (;;)
    {
        battlefield.turn = shared ? 0 : nextArmy(battlefield, battlefield.turn);

        // Once the result is known, the battle closes on the first army's turn.
        if ((battlefield.review != 0) && (battlefield.turn == 0))
        {
            closeReview(game);
            return;
        }

        battle.skippedOpponents = !shared && (battlefield.turn == outgoing);

        if (!scoreTurn(game))
        {
            return;
        }

        // An army without units still pays for objectives and starts a round, but can't play it.
        if (shared || (battlefield.review != 0) || hasUnits(battlefield, battlefield.turn))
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
void passTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    battle->strikeUsed = false;

    if ((battlefield.turn == battlefield.viewer) && !battle->noSelection)
    {
        game.events(battle_event::TurnEnding{});
    }

    battle->markerTime = marker_state::markerAbsent;

    startNextTurn(game, battlefield, *battle);
}

void endPlayerTurn(BattleGame & game)
{
    passTurn(game);

    // End Turn cycles after the autosave, even if a new round opens
    // with a handover card for the same viewer.
    const auto & battlefield = game.battlefield;

    if ((game.sharedTurn != 0) && battlefield.battle && !battlefield.battle->awaitingAnswer && (battlefield.review != 2) &&
        (battlefield.turn == battlefield.viewer) && !battlefield.battle->noSelection &&
        (battlefield.battle->phase.idle() || battlefield.battle->phase.is(Phase::Handover)))
    {
        cycleUnit(game, battlefield.selected);
    }
}

void announceTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;

    if ((battlefield.review != 0) && !isHuman(battlefield, battlefield.turn))
    {
        battlefield.battle->phase.rest();
        return;
    }

    battlefield.battle->awaitingStart = true;
    game.events(battle_event::TurnAnnounced{});
}
