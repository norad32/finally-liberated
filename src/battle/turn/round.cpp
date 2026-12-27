#include "battle/turn/round.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/morale.hpp"
#include "fl/battle/allowance.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace
{

constexpr unsigned snapFireMask = 0xf0ffU;
constexpr unsigned twoFourthShots = 0x2000U;
constexpr unsigned twoSecondShots = 0x20U;
constexpr int repairThreshold = 10;
constexpr unsigned shieldState = unit_flag::destroyed | unit_flag::shielded;
constexpr unsigned retreatOrders = unit_flag::withdrawing | unit_flag::inCloseCombat | unit_flag::noOrders;
constexpr int effectOffsetMs = 751;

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

} // namespace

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

namespace
{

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

} // namespace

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
