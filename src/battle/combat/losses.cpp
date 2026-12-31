#include "battle/combat/losses.hpp"
#include "battle/combat/combat_rules.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/buildings.hpp"
#include "fl/battle/deflector_shield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{

constexpr int lossDelayMs = 500;
constexpr int shadowDepth = -6;

void beginLoss(BattleGame & game, const Unit & target)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    game.events(battle_event::MotionStopped{.unitIndex = battlefield.unitIndex(target)});

    if (!battle->noSelection && (&target == &battlefield.units.at(battlefield.selected)))
    {
        battle->activity.finishUnit(lossDelayMs);
    }
}

void loseDeflectorShield(BattleGame & game, const Unit & target)
{
    // The deflection footprint disappears immediately, while the detached
    // deflector shield plays its final sequence at the wreck.
    rebuildDeflectorShields(game.battlefield);
    game.events(battle_event::DeflectorShieldLost{.unitIndex = game.battlefield.unitIndex(target)});
}

void loseUnit(BattleGame & game, Unit & target, bool armed, int16_t * loss)
{
    Battlefield & battlefield = game.battlefield;
    int & moraleScore = battlefield.armies.at(target.armyIndex).moraleScore;
    moraleScore = std::max(0, moraleScore - target.unitType->cost);
    *loss = chargeLoss(*loss, target, 0);
    target.flags |= unit_flag::destroyed;
    target.detached = true;

    if (target.unitType->key == unit_key::dragster)
    {
        loseDeflectorShield(game, target);
    }

    target.route = Route{};
    target.target = -1;
    target.undo.valid = false;
    bool empty = battlefield.armies.at(target.armyIndex).missingUnits.at(target.detachment) == 0U;

    for (const Unit & other : battlefield.allUnits())
    {
        if (sameDetachment(other, target) && !other.detached)
        {
            empty = false;
        }
    }

    if (empty)
    {
        battlefield.armies.at(target.armyIndex).detachmentFlags.at(target.detachment) |= detachment_flag::empty;
        clearDefeatedArmy(battlefield, target.armyIndex);
    }

    if (armed && ((target.unitType->flags & unit_type_flag::noWreck) == 0U))
    {
        markWreck(battlefield.map, *target.unitType, target.position, unitFrame(target));
    }

    refreshBuildings(battlefield, target.position, target.position);
}

int loseSquadMember(BattleGame & game, Unit & target, bool armed)
{
    beginLoss(game, target);
    Battlefield & battlefield = game.battlefield;
    int16_t * loss = &battlefield.armies.at(target.armyIndex).losses.at(target.detachment);
    int squadMember = 4;
    const int otherSquadMembers = combat::survivors(target) - 1;

    if (target.isSquad() && (otherSquadMembers > 0))
    {
        *loss = chargeLoss(*loss, target, 3);
        int rank = Dice{game.random}.roll("remove_figure:1") % otherSquadMembers;

        for (int i = 0; i < 4; i++)
        {
            if (target.isAlive(i) && ((rank--) == 0))
            {
                squadMember = i;
                break;
            }
        }
    }
    else
    {
        loseUnit(game, target, armed, loss);
    }

    return squadMember;
}

} // namespace

void combat::beginCrash(BattleGame & game, Unit & unit, Loss & item)
{
    auto & battle = *game.battlefield.battle;
    battle.activity.crash();
    item.crashingUnit = game.battlefield.unitIndex(unit) + 1;
    item.crashDepth = unit.altitude;
    item.y -= unit.altitude - unit.flightDelta;
    item.shadowY = item.y + unit.altitude + 3;
    item.crashSteps = (unit.altitude / board::elevationStep) * static_cast<int>(UnitTiming::actionFrames);
    item.shadowDepth = shadowDepth;
    item.crashFrame = 0;
    item.fallingMs = 0;
    unit.altitude = 0;
}

namespace
{

/* Record the actual sprite position. A completed walk can stop a few pixels short of the
   projected formation. */
Pixel bodyPosition(const Battlefield & battlefield, const Unit & unit, int squadMember)
{
    const bool squad = unit.isSquad();

    if (squad && unit.arrived)
    {
        return {.x = unit.squadMembers.at(squadMember).x, .y = unit.squadMembers.at(squadMember).y};
    }

    Pixel offset;

    if (squad)
    {
        offset = memberOffset(unit, squadMember);
    }

    return {.x = (unit.position.x * board::tilePixels) + offset.x, .y = groundY(battlefield.map, unit.position) + offset.y};
}

void showLoss(BattleGame & game, Unit & target, int squadMember)
{
    const Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    game.events(battle_event::SquadMemberLost{.unitIndex = battlefield.unitIndex(target)});
    const int rotation = Dice{game.random}.roll(squadMember == board::squadLeader ? "raw_casualty:1" : "remove_figure:2") % 3;
    const bool squad = target.isSquad();
    Loss & item = battle->losses.at(battle->lossCount);
    item.inSquad = squad;
    item.key = target.unitType->key;
    item.tile = target.position;
    const Pixel point = bodyPosition(battlefield, target, squadMember);
    item.x = point.x;
    item.y = point.y;
    battle->lossCount++;

    if (squad)
    {
        /* A reused squad member sprite stays hidden until reload. A falling squad leader, by contrast, becomes
           visible immediately. */
        if ((squadMember == board::squadLeader) || hasLineOfSight(battlefield.viewer, target))
        {
            game.events(battle_event::SquadMemberFell{
                .unitIndex = battlefield.unitIndex(target),
                .squadMember = squadMember,
                .lossIndex = battle->lossCount - 1,
            });
        }

        // The falling sprite still uses this member's delay.
        target.squadMemberDelays.at(squadMember) = 0;
    }

    const int frame = unitFrame(target);
    constexpr unsigned entrenchedBit = 0x1000U;
    constexpr unsigned fallingPose = 0x400U;
    const bool entrenched =
        squadMember == board::squadLeader ? binary::masked(frame, entrenchedBit) != 0 : target.squadMembersEntrenched;
    const auto direction = static_cast<unsigned>(board::facing(frame + rotation - 1));
    item.frame = static_cast<int>(fallingPose | (entrenched ? entrenchedBit : 0U) | direction);

    if (target.isFlyer())
    {
        combat::beginCrash(game, target, item);
        return;
    }

    /* Record infantry immediately. Vehicles enter the persisted list only after their 500 ms
       pose ends. */
    if (item.inSquad || (target.unitType->unitClass() == UnitClass::Cavalry))
    {
        battle->lossOrder.at(battle->recordedCount++) = battle->lossCount - 1;
    }
    else
    {
        item.fallingMs = lossDelayMs;
    }

    if (target.unitType->unitClass() == UnitClass::Bike)
    {
        game.events(battle_event::BikeDestroyed{.x = item.x, .y = item.y});
    }

    if (!item.inSquad && (target.timing->layers > 1))
    {
        game.events(
            battle_event::VehicleWrecked{.unitIndex = battlefield.unitIndex(target), .lossIndex = battle->lossCount - 1});
    }
}

Unit * passenger(Battlefield & battlefield, const Unit & transport, int passengerOrder)
{
    for (Unit & unit : battlefield.allUnits())
    {
        if ((unit.transportId == transport.id) && (unit.passengerOrder == passengerOrder))
        {
            unit.transportId.reset();
            unit.passengerOrder = unit.transferAction = 0;
            return &unit;
        }
    }

    return nullptr;
}

void removePassengers(BattleGame & game, Unit & target)
{
    // Process passengers in embarking order before the transport's
    // falling pose. Units lost while embarked leave no visible debris.
    struct Manifest
    {
        Unit * transport;
        int passengerOrder;
        int squadMember;
    };
    std::vector<Manifest> pending{{.transport = &target, .passengerOrder = 1, .squadMember = 0}};

    while (!pending.empty())
    {
        auto & frame = pending.back();

        if (std::cmp_greater(frame.passengerOrder, frame.transport->unitType->transportCapacity))
        {
            if (frame.transport != &target)
            {
                frame.transport->squadMemberDelays.at(frame.squadMember) = 0;
            }

            pending.pop_back();
            continue;
        }

        Unit * current = passenger(game.battlefield, *frame.transport, frame.passengerOrder++);

        if (current == nullptr)
        {
            continue;
        }

        while (!current->isDestroyed())
        {
            const int squadMember = loseSquadMember(game, *current, false);

            if (current->isDestroyed() && ((current->unitType->flags & unit_type_flag::transport) != 0U))
            {
                pending.push_back({.transport = current, .passengerOrder = 1, .squadMember = squadMember});
                break;
            }

            current->squadMemberDelays.at(squadMember) = 0;
        }
    }
}

} // namespace

void combat::removeSquadMember(BattleGame & game, Unit & target, bool armed)
{
    if (target.isDestroyed())
    {
        return;
    }

    const int squadMember = loseSquadMember(game, target, armed);

    if (target.isDestroyed() && ((target.unitType->flags & unit_type_flag::transport) != 0U))
    {
        removePassengers(game, target);
    }

    if (armed)
    {
        showLoss(game, target, squadMember);
    }
    else
    {
        target.squadMemberDelays.at(squadMember) = 0;
    }
}

void combat::thinSquad(BattleGame & game, Unit & target)
{
    while (target.isSquad() && (combat::survivors(target) > 1))
    {
        combat::removeSquadMember(game, target, true);
    }
}

void combat::removeAllSquadMembers(BattleGame & game, Unit & target, bool armed)
{
    while (!target.isDestroyed())
    {
        combat::removeSquadMember(game, target, armed);
    }
}

void combat::applyLoss(BattleGame & game, Unit & unit, const char * site)
{
    game.events(battle_event::ActionTraced{.site = site, .unitIndex = game.battlefield.unitIndex(unit)});

    combat::removeSquadMember(game, unit, true);
}

void combat::impactLoss(BattleGame & game, Unit & unit, const char * site)
{
    const Battle * battle = game.battlefield.battle.get();
    const int before = battle->lossCount;
    combat::applyLoss(game, unit, site);

    if ((battle->lossCount > before) && ((unit.flags & (unit_flag::squad | unit_flag::flyer)) == 0U) &&
        (unit.unitType->unitClass() != UnitClass::Cavalry))
    {
        game.events(battle_event::WreckIgnited{.lossIndex = before});
    }
}

void routLoss(BattleGame & game, Unit & unit)
{
    /* No weapon: the other squad members are removed in random order, but there
       are no falling-pose draws, blocked tiles or battle-list entries. */
    game.events(battle_event::ActionTraced{.site = "withdraw_actors:1", .unitIndex = game.battlefield.unitIndex(unit)});

    combat::removeAllSquadMembers(game, unit, false);
}

bool combat::advanceCrash(BattleGame & game, int lossIndex, int elapsed)
{
    auto & battlefield = game.battlefield;
    auto & battle = *battlefield.battle;
    Loss & item = battle.losses.at(lossIndex);
    const int index = item.crashingUnit - 1;
    const auto & unit = battlefield.units.at(index);
    const auto & steps = unit.timing->crash.at(board::facing(item.frame));

    if (item.fallingMs != 0)
    {
        item.fallingMs -= elapsed;
    }

    while (item.fallingMs <= 0)
    {
        if (item.crashFrame == item.crashSteps)
        {
            item.crashingUnit = 0;
            item.fallingMs = 0;

            if (!battle.noSelection && (battlefield.selected == index))
            {
                battle.activity.finishUnit(combat::pauseMs);
            }
            else
            {
                battle.activity.pause(combat::pauseMs);
            }

            game.events(battle_event::UnitCrashed{.unitIndex = index});
            game.events(battle_event::WreckIgnited{.lossIndex = lossIndex});
            return true;
        }

        const CrashStep & step = steps.at(static_cast<size_t>(item.crashFrame) % steps.size());
        item.y += step.dy;
        item.crashDepth += step.depth;
        item.shadowY += step.dy + step.shadowDy;
        item.shadowDepth += step.depth + step.shadowDepth;
        item.fallingMs += step.ms;
        item.crashFrame++;
    }

    return false;
}
