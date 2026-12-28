#include "battle/weapons/firing.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/board/rotation.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/units/undo.hpp"
#include "battle/weapons/launch.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstddef>
#include <utility>
#include <variant>

namespace
{

constexpr unsigned outOfAction = unit_flag::inactive | unit_flag::retreating;

} // namespace

void combat::finishLaunch(Unit & unit)
{
    constexpr unsigned spentLauncher = unit_flag::noOrders | unit_flag::embarked;
    constexpr unsigned missileSlot = binary::bit(3);
    constexpr unsigned missileChannel = binary::bit(4);

    if ((unit.flags & unit_flag::thirdBankUsed) == 0U)
    {
        return;
    }

    unit.flags &= ~unit_flag::thirdBankUsed;

    if (unit.unitType->unitClass() == UnitClass::Vehicle)
    {
        // It stays linked for later saves but no longer occupies a tile.
        unit.flags |= spentLauncher;
    }
    else if (unit.unitType->key == unit_key::warlord)
    {
        unit.disabledSlots |= missileSlot;
        unit.markedSlots |= missileSlot;
        unit.damagedChannels |= missileChannel;
    }
}

namespace
{

void spendWeapon(Unit & unit, int bank, bool isSnapFire)
{
    const int cost = weapon_bank::cost(bank);
    unit.flags &= ~binary::bit(static_cast<int>(binary::highByteShift) + bank);

    if (bank == 2)
    {
        unit.flags |= unit_flag::thirdBankUsed;
    }

    if (isSnapFire)
    {
        unit.snapFireShots -= cost;
        return;
    }

    const bool last = weapon_bank::value(unit.uses, bank) == 1;
    unit.uses -= cost;

    if (unit.isAircraft())
    {
        return;
    }

    if ((bank == 2) || (last && ((unit.flags & unit_flag::moveOrFire) != 0U)))
    {
        unit.movement = 0;
    }
    else if ((unit.flags & unit_flag::fireAndMove) != 0U)
    {
        unit.movement -= unit.unitType->speed;

        unit.movement = std::max(unit.movement, 0);

        unit.flags &= ~unit_flag::fireAndMove;
    }
}

} // namespace

namespace
{

// The others have missed and are only seen flying on.
bool hasEffect(const Projectile & shot)
{
    if ((shot.result != combat::ImpactResult::None) || (shot.area != 0))
    {
        return true;
    }

    switch (shot.weapon->effect())
    {
        case WeaponEffect::BarrageMissile:
        case WeaponEffect::WarpMissile:
        case WeaponEffect::VortexMissile:
        case WeaponEffect::PulsaRokkit:
        case WeaponEffect::Flame:
            return true; // Decided on the way or on landing.

        case WeaponEffect::LiftaDroppa:
            return shot.isLifting();

        case WeaponEffect::WeirdboyTower:
            return std::holds_alternative<TowerOverload>(shot.data);

        case WeaponEffect::AreaShot:
        case WeaponEffect::BubbleChukka:
        case WeaponEffect::DestroyerRockets:
        case WeaponEffect::KustomKannon:
        case WeaponEffect::Snapper:
        case WeaponEffect::Shot:
            break;
    }

    return false;
}

} // namespace

/* A miss can still be visible beyond the target when contact ends.
   Keep its sprite independent of the next gunner's attack. */
void releaseMisses(Battle & battle)
{
    int active = 0;

    for (int i = 0; i < battle.shotCount; i++)
    {
        const Projectile projectile = battle.shots.at(i);

        if (hasEffect(projectile))
        {
            battle.shots.at(active++) = projectile;
        }
        else
        {
            weapon::leaveTrail(battle, projectile);
        }
    }

    battle.shotCount = active;
}

void combat::tickRecoil(Unit & unit, int elapsed)
{
    unit.recoilPending = false;

    if (unit.recoil == 0)
    {
        return;
    }

    unit.recoilTime -= elapsed;

    if (unit.recoilTime <= 0)
    {
        finishLaunch(unit);
        unit.recoil = unit.recoilTime = 0;
    }
}

namespace
{

const UnitTiming::Directions & recoilTimes(const Unit & unit, size_t bank)
{
    const UnitTiming & timing = *unit.timing;
    const bool dugIn = unit.dugIn && (bank < timing.dugInRecoil.size()) && (timing.dugInRecoil.at(bank).front().count != 0);
    return dugIn ? timing.dugInRecoil.at(bank) : timing.recoil.at(bank);
}

void startFiringPose(Unit & unit, UnitView & unitView, const UnitTiming::Directions & directions, int pose)
{
    const auto & times = directions.at(board::heading(unit.position.facing));

    if (times.count == 0)
    {
        return;
    }

    unit.recoilTime = times.total();

    if (unit.recoilTime <= 0)
    {
        return;
    }

    unit.recoilPending = true;
    unit.recoil = pose;

    if (!unit.isSquad())
    {
        unitView.poseDelay.at(board::leader) = -unit.recoilTime;
    }
    else
    {
        for (int i = 0; i < board::squadMembers; i++)
        {
            unitView.poseDelay.at(i) = -unit.recoilTime - (times.count * unit.memberDelays.at(i));
        }

        unit.recoilTime += times.count * unit.memberDelays.at(board::leader);
    }
}

} // namespace

void combat::startRecoil(Unit & unit, UnitView & unitView, int bank)
{
    constexpr int recoilBit = 5;

    if (bank < 3)
    {
        startFiringPose(unit, unitView, recoilTimes(unit, bank), static_cast<int>(binary::bit(recoilBit + bank)));
    }
}

namespace
{

/* Anti-air mounts share a running distance. Each halves the distance inherited by later
   mounts, even on a miss. */
bool mountReaches(const Weapon & weapon, const Unit & unit, int * range)
{
    if ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U)
    {
        if ((weapon.flags & weapon_flag::antiAir) != 0U)
        {
            *range /= 2;
        }
        else if (*range > combat::strikeRange)
        {
            return false;
        }
    }

    return weaponReaches(weapon, *range);
}

int shotLimit(const Unit & unit, const WeaponProfile & profile)
{
    int shots = 0;

    for (int i = profile.first; i < profile.end; i++)
    {
        const Weapon * weapon = unitWeapon(unit, i);
        const WeaponEffect effect = weapon != nullptr ? weapon->effect() : WeaponEffect::Shot;
        const bool burst = (effect == WeaponEffect::KustomKannon) || (effect == WeaponEffect::LiftaDroppa) ||
                           (effect == WeaponEffect::WeirdboyTower);
        shots += burst ? combat::burstLimit : 1;
    }

    return shots;
}

void observeVolley(const BattleGame & game, const Unit & unit, bool isSnapFire)
{
    const Battlefield & battlefield = game.battlefield;

    if (isSnapFire || !isHuman(battlefield, unit.side))
    {
        game.events(battle_event::ActionTraced{
            .site = isSnapFire ? "reserve_fire:1" : "computer_order:1",
            .unitIndex = battlefield.unitIndex(unit),
        });
    }
}

void faceTarget(BattleGame & game, Unit & unit, const Unit & target, bool isSnapFire)
{
    Battlefield & battlefield = game.battlefield;
    const Position from = unit.position;
    const int direction = tileDirection(from.x, from.y, target.position.x, target.position.y, board::heading(from.facing));

    if (isSnapFire)
    {
        retainFootprint(battlefield, unit, direction);
    }

    const bool rotate = direction != board::heading(unitFrame(unit));
    unit.position.facing = board::standing(direction);

    if (unit.unitType->isWide() && !isSnapFire && (rotate || (battlefield.turn != battlefield.viewer)))
    {
        unit.stripped = unit.unmarkedRotation = false;
    }

    game.events(battle_event::UnitActed{.unitIndex = battlefield.unitIndex(unit), .atTarget = true});

    // Turning in place projects the squad only on a new bearing.
    // Snap Fire and hidden AI orders reposition it directly.
    if (rotate || isSnapFire || (battlefield.turn != battlefield.viewer))
    {
        unit.arrived = false;
        scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});
    }
}

bool hasRoom(const Battle & battle, int shots)
{
    return std::cmp_less_equal(battle.shotCount + shots, battle.shots.size());
}

void spendDetachmentUses(const Unit & attacker, Battlefield & battlefield, const Weapon & weapon)
{
    if ((weapon.flags & weapon_flag::groupFire) == 0U)
    {
        return;
    }

    for (Unit & other : battlefield.allUnits())
    {
        if (sameDetachment(other, attacker) && !other.detached)
        {
            other.uses = 0;
        }
    }
}

void finishFiring(Battlefield & battlefield, Unit & unit, int bank, bool isSnapFire)
{
    if (unit.timing->charge.front().count != 0)
    {
        startFiringPose(unit, battlefield.viewOf(unit), unit.timing->charge, board::charge);
    }
    else
    {
        combat::startRecoil(unit, battlefield.viewOf(unit), bank);
    }

    if (!isSnapFire)
    {
        battlefield.battle->bank = weaponProfile(unit, battlefield.battle->bank).bank;
    }

    unit.flags |= unit_flag::acted;
    battlefield.actionMode = 1;
}

} // namespace

bool fireBank(BattleGame & game, Unit & attacker, Unit & target, int bank, bool isSnapFire)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if (!target.isActive())
    {
        return false;
    }

    /* A trailing blast can release contact while a later salvo is still
       in flight. Keep its impacts live, but restart the launch delays
       and camera tracking for the reacting gunner. */
    if (battle->phase.idle() || isSnapFire)
    {
        releaseMisses(*battle);
    }

    const WeaponProfile profile = weaponProfile(attacker, bank);
    bank = profile.bank;

    if (!hasRoom(*battle, shotLimit(attacker, profile)))
    {
        return false;
    }

    battle->volleyStart = battle->shotCount;
    battle->impactForgotten = false;
    observeVolley(game, attacker, isSnapFire);

    int range = combat::separation(attacker, target);
    const Weapon * fired = nullptr;
    const int previous = isSnapFire ? battlefield.unitIndex(target) : attacker.target;
    attacker.target = battlefield.unitIndex(target);
    const bool inBubble = (attacker.flags & unit_flag::inBubble) != 0U;
    Unit & victim = inBubble ? attacker : target;

    for (int i = profile.first; i < profile.end; i++)
    {
        const Weapon * weapon = unitWeapon(attacker, i);
        range = inBubble ? 0 : range;

        if ((weapon == nullptr) || ((attacker.disabledSlots & binary::bit(i)) != 0U) || !mountReaches(*weapon, target, &range))
        {
            continue;
        }

        if (fired == nullptr)
        {
            fired = weapon;
            faceTarget(game, attacker, target, isSnapFire);
            spendWeapon(attacker, bank, isSnapFire);
        }

        spendDetachmentUses(attacker, battlefield, *weapon);

        // As in the original, a Bubble Chukka wastes its turn on infantry.
        if ((weapon->effect() == WeaponEffect::BubbleChukka) && target.unitType->isInfantry())
        {
            return false;
        }

        weapon::launch(game, attacker, &victim, i, previous, nullptr);
    }

    attacker.flags &= ~unit_flag::inBubble;

    if (fired == nullptr)
    {
        return false;
    }

    game.events(battle_event::ShotFired{.unitIndex = battlefield.unitIndex(attacker), .weapon = fired});

    // A misfire that destroys the gun has already set the wait for the next unit.
    if ((battle->shotCount == battle->volleyStart) && !battle->phase.is(Phase::UnitDone))
    {
        battle->phase.pause(combat::pauseMs);
    }

    finishFiring(battlefield, attacker, bank, isSnapFire);
    battle->reacting = isSnapFire;

    if (battlefield.turn == battlefield.viewer)
    {
        game.events(battle_event::AttackPending{});
    }

    return true;
}

namespace
{

bool canFireAtCell(const Weapon & weapon)
{
    return (weapon.effect() == WeaponEffect::AreaShot) || (weapon.effect() == WeaponEffect::PulsaRokkit);
}

bool canFire(const Unit & unit, int slot, int distance)
{
    return ((unit.disabledSlots & binary::bit(slot)) == 0U) && weaponReaches(*unitWeapon(unit, slot), distance);
}

int mountEnd(const Unit & unit, const WeaponProfile & profile)
{
    int end = profile.first;

    while ((end < profile.end) && (((unit.disabledSlots & binary::bit(end)) != 0U) || (unitWeapon(unit, end) != nullptr)))
    {
        end++;
    }

    return end;
}

// Returns zero if any weapon in range needs a unit as its target.
int countCellWeapons(const Unit & unit, const WeaponProfile & profile, int distance)
{
    int count = 0;

    for (int i = profile.first; i < mountEnd(unit, profile); i++)
    {
        if (!canFire(unit, i, distance))
        {
            continue;
        }

        if (!canFireAtCell(*unitWeapon(unit, i)))
        {
            return 0;
        }

        count++;
    }

    return count;
}

// Returns true once the unit has fired. It may have to turn first.
bool fireAtCell(BattleGame & game, Unit & unit, Position cell, int bank, const WeaponProfile & profile)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const Position from = unit.position;
    int distance = staggeredDistance(from, cell);
    const int count = countCellWeapons(unit, profile, distance);

    if (count == 0)
    {
        return false;
    }

    releaseMisses(battle);

    if (!hasRoom(battle, count))
    {
        return false;
    }

    game.events(battle_event::UnitActed{.unitIndex = battlefield.unitIndex(unit), .atTarget = true});
    cancelUndo(battlefield);
    battle.areaFocus = cell;
    game.events(battle_event::AttackPending{});
    game.events(battle_event::AttackStarted{.unitIndex = battlefield.unitIndex(unit)});

    const int direction = tileDirection(from.x, from.y, cell.x, cell.y, board::heading(unitFrame(unit)));

    if (rotateUnit(unit, direction, false))
    {
        battle.phase.rotateToFire(bank);
        battle.rotationPending = battle.cellOrder = true;
        return false;
    }

    if ((unit.flags & unit_flag::inBubble) != 0U)
    {
        unit.flags &= ~unit_flag::inBubble;
        battle.areaFocus = from;
        distance = 0;

        if (countCellWeapons(unit, profile, distance) == 0)
        {
            return false;
        }
    }

    battle.volleyStart = battle.shotCount;
    battle.impactForgotten = false;
    spendWeapon(unit, bank, false);
    const Weapon * first = nullptr;

    for (int i = profile.first; i < mountEnd(unit, profile); i++)
    {
        if (!canFire(unit, i, distance))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);
        first = first == nullptr ? weapon : first;
        spendDetachmentUses(unit, battlefield, *weapon);
        weapon::launch(game, unit, nullptr, i, -1, &battle.areaFocus);
    }

    game.events(battle_event::ShotFired{.unitIndex = battlefield.unitIndex(unit), .weapon = first});
    return true;
}

} // namespace

/* A cell order turns before spending the first eligible mount. The camera follows the
   gunner and later the scattered impact point. */
bool fireCell(BattleGame & game, Position cell)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    battle->cellOrder = false;

    if (!battle->phase.idle() || battle->noSelection || (battlefield.review != 0) || (battlefield.turn != battlefield.viewer) ||
        (mapCell(battlefield.map, cell.x, cell.y) == nullptr))
    {
        return false;
    }

    Unit & attacker = battlefield.units.at(battlefield.selected);
    const int bank = battle->bank;
    const WeaponProfile profile = weaponProfile(attacker, bank);

    if (!profile.indirect || (profile.bank != battle->bank) || (attacker.side != battlefield.viewer))
    {
        return false;
    }

    if (fireAtCell(game, attacker, cell, bank, profile))
    {
        finishFiring(battlefield, attacker, bank, false);
        return true;
    }

    return battle->cellOrder;
}

bool fireSelected(BattleGame & game, const char * site)
{
    Battlefield & battlefield = game.battlefield;
    Unit & attacker = battlefield.units.at(battlefield.selected);

    if ((attacker.side != battlefield.viewer) || (battlefield.turn != battlefield.viewer) || (battlefield.review != 0) ||
        !battlefield.battle->phase.idle())
    {
        return false;
    }

    if ((attacker.uses != 0) || (attacker.target < 0) || battlefield.units.at(attacker.target).isDestroyed())
    {
        chooseTarget(battlefield, attacker, false);
    }

    game.events(battle_event::ActionTraced{.site = site, .unitIndex = battlefield.unitIndex(attacker)});

    if ((attacker.target < 0) || (attacker.uses == 0))
    {
        game.events(battle_event::TargetMissing{});
        return false;
    }

    Battle * battle = battlefield.battle.get();
    const Unit & target = battlefield.units.at(attacker.target);
    game.events(battle_event::UnitActed{.unitIndex = battlefield.unitIndex(attacker), .atTarget = true});

    game.events(battle_event::AttackStarted{.unitIndex = battlefield.unitIndex(attacker)});

    const int direction = tileDirection(
        attacker.position.x, attacker.position.y, target.position.x, target.position.y, board::heading(unitFrame(attacker)));

    if (rotateUnit(attacker, direction, false))
    {
        /* A turn consumes no ammunition. The slow phase timer retries
           the attack with the same weapon bank after each octant. */
        battle->phase.rotateToFire(battle->bank);
        game.events(battle_event::AttackPending{});
        battle->rotationPending = true;
        battle->cellOrder = false;
        return true;
    }

    game.events(battle_event::PanelChanged{});

    if (fireBank(game, attacker, battlefield.units.at(attacker.target), battlefield.battle->bank, false))
    {
        cancelUndo(battlefield);
        return true;
    }

    return false;
}

namespace
{

struct Reaction
{
    Unit * unit{};
    int value{};
    int bank{4};
};

void rateSnapFireBanks(BattleGame & game, const Unit & target, Unit & attacker, Reaction & best)
{
    // Every bank inherits the distance that anti-air mounts have halved.
    int range = combat::separation(attacker, target);

    for (int bank = 0; bank < 4; bank++)
    {
        if ((bank == 2) || (weapon_bank::value(attacker.snapFireShots, bank) == 0))
        {
            continue;
        }

        const WeaponProfile profile = weaponProfile(attacker, bank);
        int value = 0;

        for (int i = profile.first; i < profile.end; i++)
        {
            const Weapon * weapon = unitWeapon(attacker, i);

            if ((weapon == nullptr) || ((weapon->effect() == WeaponEffect::AreaShot) && (target.altitude > 1)) ||
                (weapon->isSpecial() && (target.altitude != 0)))
            {
                continue;
            }

            if (mountReaches(*weapon, target, &range))
            {
                value += targetValue(game.battlefield, Dice{game.rng}, attacker, target, i);
            }
        }

        if ((value > best.value) || ((value == best.value) && (profile.bank > best.bank)))
        {
            best = {.unit = &attacker, .value = value, .bank = profile.bank};
        }
    }
}

} // namespace

bool snapFire(BattleGame & game, Unit & target)
{
    if (((target.flags & outOfAction) != 0U) || ((target.flags & unit_flag::acted) == 0U))
    {
        return false;
    }

    target.flags &= ~unit_flag::acted;
    Battlefield & battlefield = game.battlefield;
    Reaction best;

    for (Unit & attacker : battlefield.allUnits())
    {
        if (!hostile(battlefield, attacker.side, target.side) || (attacker.snapFireShots == 0) || !attacker.isActive())
        {
            continue;
        }

        if (!hasLineOfSight(battlefield.map, target, attacker))
        {
            continue;
        }

        rateSnapFireBanks(game, target, attacker, best);
    }

    const bool moving = battlefield.battle->phase.is(Phase::Moving);

    if ((best.unit == nullptr) || !fireBank(game, *best.unit, target, best.bank, true))
    {
        return false;
    }

    /* A reaction interrupts movement before the usual route-completion
       callback. The player can no longer roll the move back. */
    if (battlefield.turn == battlefield.viewer)
    {
        cancelUndo(battlefield);

        if (moving)
        {
            battlefield.battle->markerTime = marker_state::markerAbsent;
        }
    }

    return true;
}
