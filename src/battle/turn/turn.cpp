#include "battle/turn/turn.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/morale.hpp"
#include "fl/battle/allowance.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_activity.hpp"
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
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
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
constexpr unsigned twoTertiaryShots = 0x2000U;
constexpr unsigned twoSecondaryShots = 0x20U;
constexpr int repairThreshold = 10;
constexpr unsigned repairMask = unit_flag::destroyed | unit_flag::multipleHits;
constexpr unsigned routOrders = unit_flag::routMovePending | unit_flag::inCloseCombat | unit_flag::done;
constexpr int effectOffsetMs = 751;

void setSnapFireShots(Unit & unit)
{
    int snapFireShots = binary::masked(unit.shotsRemaining, snapFireMask);

    if (binary::masked(snapFireShots, twoTertiaryShots) != 0)
    {
        snapFireShots -= weapon_bank::cost(weapon_bank::tertiary);
    }

    if (binary::masked(snapFireShots, twoSecondaryShots) != 0)
    {
        snapFireShots -= weapon_bank::cost(weapon_bank::secondary);
    }

    if (binary::masked(snapFireShots, 2U) != 0)
    {
        snapFireShots--;
    }

    unit.snapFireShots = snapFireShots;
}

} // namespace

bool hasOrders(const Battlefield & battlefield, int armyIndex)
{
    const auto & flags = battlefield.armies.at(armyIndex).detachmentFlags;
    return std::ranges::any_of(battlefield.allUnits(),
                               [&flags, armyIndex](const Unit & unit)
                               {
                                   return (unit.armyIndex == armyIndex) && !unit.detached && unit.isActive() &&
                                          ((flags.at(unit.detachment) & detachment_flag::done) == 0U);
                               });
}

void finishOrders(Battlefield & battlefield, int detachment)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (((detachment < 0) || (detachment == i)) &&
            (battlefield.armies.at(battlefield.currentPlayer).cards.at(i) != nullptr))
        {
            battlefield.armies.at(battlefield.currentPlayer).detachmentFlags.at(i) |= detachment_flag::done;
        }
    }

    for (Unit & f : battlefield.allUnits())
    {
        f.undo.valid = false;

        if ((f.armyIndex != battlefield.currentPlayer) || f.detached || ((detachment >= 0) && (f.detachment != detachment)))
        {
            continue;
        }

        setSnapFireShots(f);
    }

    battlefield.detachmentActivated = 0;
}

/* Kustom Force Field overload uses the outgoing turn number. Regeneration rolls once per initially
   depleted shield, even after a successful roll. */
void repairExtended(BattleGame & game, Unit & unit)
{
    const Dice dice{game.random};
    const auto shieldType = unit.unitType->shieldType;

    if ((shieldType == shield_type::kustomForceField) && (unit.shieldsDown < unit.shields))
    {
        int total = 0;

        for (int i = 0; i < game.battlefield.turn; i++)
        {
            total += 1 + (dice.roll("repair_extended:1") % board::dieSides);
        }

        if (total >= repairThreshold)
        {
            const int failure = dice.roll("repair_extended:3") % 3;

            if (failure != 0)
            {
                unit.shieldsDown = unit.shields;
            }

            if (failure == 2)
            {
                unit.hitsTaken = 1 + (dice.roll("repair_extended:2") % 3);
            }
        }
    }

    if (shieldType == shield_type::voidShield)
    {
        for (int i = unit.shieldsDown; i > 0; i--)
        {
            if ((dice.roll("repair_extended:4") % 3) == 0)
            {
                unit.shieldsDown--;
            }
        }
    }

    if (unit.markedWeaponSlotsAndDrive != unit.disabledWeaponSlotsAndDrive)
    {
        if (((unit.disabledWeaponSlotsAndDrive & drive_flag::destroyed) != 0U) && ((dice.roll("repair_extended:6") % 3) == 0))
        {
            unit.disabledWeaponSlotsAndDrive &= ~drive_flag::destroyed;
        }

        if (((unit.disabledWeaponSlotsAndDrive & drive_flag::damaged) != 0U) && ((dice.roll("repair_extended:7") % 3) == 0))
        {
            unit.disabledWeaponSlotsAndDrive &= ~drive_flag::damaged;
        }
    }
}

void prepareTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if ((battlefield.review != 0) && !battle->noSelection)
    {
        const Unit & selected = battlefield.units.at(battlefield.selected);
        battle->reviewMovementPoints = selected.movementPoints;
        battle->reviewShotsRemaining = selected.shotsRemaining;
        battle->reviewLosses = battlefield.armies.at(selected.armyIndex).losses.at(selected.detachment);
    }

    for (Unit & unit : battlefield.allUnits())
    {
        if (((game.playMode != 0) || (unit.armyIndex == battlefield.currentPlayer)) &&
            ((unit.flags & repairMask) == unit_flag::multipleHits))
        {
            repairExtended(game, unit);
        }
    }

    for (int armyIndex = 0; armyIndex < battlefield.armyCount; armyIndex++)
    {
        if ((game.playMode == 0) && (armyIndex != battlefield.currentPlayer))
        {
            continue;
        }

        for (int j = 0; j < board::detachmentSlots; j++)
        {
            const DetachmentCard * card = battlefield.armies.at(armyIndex).cards.at(j);

            if (card == nullptr)
            {
                continue;
            }

            /* Mark detachments done before routed units get temporary movement points. */
            battlefield.armies.at(armyIndex).detachmentFlags.at(j) |= detachment_flag::done;

            if ((battlefield.armies.at(armyIndex).detachmentFlags.at(j) & detachment_flag::empty) != 0U)
            {
                battlefield.armies.at(armyIndex).losses.at(j) = 0;
                continue;
            }

            testMorale(battlefield, Dice{game.random}, armyIndex, j);
        }
    }

    if (battlefield.currentPlayer == 0)
    {
        battlefield.turn++;
    }
}

namespace
{

void applyLossPenalty(Battlefield & battlefield, Unit & unit)
{
    constexpr int percent = 100;
    constexpr std::array suppressionBanks = {1U, 0x10U, 0x1000U};
    const int reduction = lossPenalty(lossPercent(battlefield.armies.at(unit.armyIndex).losses.at(unit.detachment),
                                                  battlefield.armies.at(unit.armyIndex).baseline.at(unit.detachment)));

    if (reduction != 0)
    {
        for (const unsigned bit : suppressionBanks)
        {
            if ((static_cast<unsigned>(unit.shotsRemaining) & (2 * bit)) != 0U)
            {
                unit.shotsRemaining -= static_cast<int>(bit);
            }
        }

        unit.movementPoints = (percent - reduction) * unit.movementPoints / percent;
    }

    if ((unit.movementPoints != 0) || (unit.shotsRemaining != 0))
    {
        battlefield.armies.at(unit.armyIndex).detachmentFlags.at(unit.detachment) &= ~detachment_flag::done;
    }
}

} // namespace

bool refreshTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    bool movingRoutedUnits = false;

    for (Unit & f : battlefield.allUnits())
    {
        if (((game.playMode == 0) && (f.armyIndex != battlefield.currentPlayer)) || f.detached)
        {
            continue;
        }

        if (f.entrenching)
        {
            f.entrenching = false;
            f.entrenched = true;
            positionSquadMembers(game, f);
        }

        refreshAllowance(f, battlefield.turn, Dice{game.random});

        if ((f.unitType->flags & unit_type_flag::transport) != 0U)
        {
            for (int j = 0; j < battlefield.count; j++)
            {
                if (battlefield.units.at(j).transportId == f.id)
                {
                    battlefield.units.at(j).initialTransportMovementPoints = static_cast<int16_t>(f.movementPoints);
                }
            }
        }

        if ((f.flags & unit_flag::routed) != 0U)
        {
            f.shotsRemaining = f.movementPoints = f.snapFireShots = 0;
            f.flags |= routOrders;

            if ((f.flags & unit_flag::embarked) == 0U)
            {
                movingRoutedUnits = true;
            }

            continue;
        }

        applyLossPenalty(battlefield, f);
    }

    return movingRoutedUnits;
}

int armMovingBarrages(Battle & battle, int currentPlayer, bool detachmentMode)
{
    int ready = 0;

    for (auto & barrage : std::span{battle.movingBarrages}.first(battle.movingBarrageCount))
    {
        if ((detachmentMode || (barrage.owner == currentPlayer)) && (barrage.stage >= MovingBarrageStage::Settling))
        {
            barrage.stage = MovingBarrageStage::Armed;
            ready++;
        }
    }

    return ready;
}

namespace
{

void handOverTurn(BattleGame & game, bool movingRoutedUnits)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if (movingRoutedUnits)
    {
        battle->activity.moveRoutedUnits();
    }
    else
    {
        battle->activity.handOver();
    }

    if (armMovingBarrages(*battle, battlefield.currentPlayer, game.playMode != 0) != 0)
    {
        battle->activity.activateMovingBarrages(movingRoutedUnits);
        battle->lastEffect = battle->animation.start() - effectOffsetMs;
    }

    if (battle->activity.is(BattleActivity::MovingRoutedUnits))
    {
        battle->noSelection = true;
    }

    /* Only the incoming local player gets a map cursor on review.
       Handing the empty field to the computer retains the button arrow. */
    if ((battlefield.currentPlayer == battlefield.viewer) && (battlefield.review != 0) && !isHotseat(battlefield) &&
        !battle->skippedOpponents)
    {
        const bool blocked = battle->noSelection ||
                             (battlefield.units.at(battlefield.selected).armyIndex == battlefield.viewer) ||
                             (battlefield.restored && (battlefield.armies.at(1).moraleScore == 0));
        game.events(battle_event::ReviewCursorRequested{.blocked = blocked});
    }

    game.events(battle_event::PhasePassed{});

    /* On return to the outgoing human, start selection from scratch before autosaving. Ending
       the phase then selects the next unit. */
    const bool cycle = battle->skippedOpponents && (battlefield.currentPlayer == battlefield.viewer);

    if (battle->skippedOpponents)
    {
        battle->activity.rest();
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

void finishTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    battlefield.battle->awaitingAnswer = false;
    prepareTurn(game);
    const bool movingRoutedUnits = refreshTurn(game);

    for (int armyIndex = 0; (game.playMode != 0) && (battlefield.review == 0) && (armyIndex < battlefield.armyCount);
         armyIndex++)
    {
        if (hasOrders(battlefield, armyIndex))
        {
            battlefield.currentPlayer = armyIndex;
            break;
        }
    }

    handOverTurn(game, movingRoutedUnits);
}
