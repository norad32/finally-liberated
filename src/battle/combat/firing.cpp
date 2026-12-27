#include "battle/combat/firing.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/step.hpp"
#include "battle/weapons/launch.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

namespace
{

constexpr unsigned outOfAction = unit_flag::inactive | unit_flag::retreating;

} // namespace

void combat::finishLaunch(Unit & unit)
{
    constexpr unsigned spentLauncher = unit_flag::cargo | unit_flag::embarked;
    constexpr unsigned missileSlot = binary::bit(3);
    constexpr unsigned missileChannel = binary::bit(4);

    if ((unit.flags & unit_flag::thirdBankUsed) == 0U)
    {
        return;
    }

    unit.flags &= ~unit_flag::thirdBankUsed;

    if ((unit.unitType->flags & unit_type_flag::kindMask) == unit_type_flag::launcher)
    {
        // It stays linked for later saves but no longer occupies a tile.
        unit.flags |= spentLauncher;
    }
    else if (unit.unitType->key == unit_key::warlord)
    {
        unit.disabled_slots |= missileSlot;
        unit.marked_slots |= missileSlot;
        unit.damaged_channels |= missileChannel;
    }
}

namespace
{

void spendWeapon(Unit * unit, int bank, bool isSnapFire)
{
    const int cost = weapon_bank::cost(bank);
    unit->flags &= ~binary::bit(static_cast<int>(binary::highByteShift) + bank);

    if (bank == 2)
    {
        unit->flags |= unit_flag::thirdBankUsed;
    }

    if (isSnapFire)
    {
        unit->snapFireShots -= cost;
        return;
    }

    const bool last = weapon_bank::value(unit->uses, bank) == 1;
    unit->uses -= cost;

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        return;
    }

    if ((bank == 2) || (last && ((unit->flags & unit_flag::moveOrFire) != 0U)))
    {
        unit->movement = 0;
    }
    else if ((unit->flags & unit_flag::fireAndMove) != 0U)
    {
        unit->movement -= unit->unitType->speed;

        unit->movement = std::max(unit->movement, 0);

        unit->flags &= ~unit_flag::fireAndMove;
    }
}

} // namespace

/* A miss can still be visible beyond the target when contact ends.
   Keep its sprite independent of the next gunner's attack. */
void releaseMisses(Battle * battle)
{
    int active = 0;

    for (int i = 0; i < battle->shot_count; i++)
    {
        const Projectile projectile = battle->shots.at(i);

        if ((projectile.result != combat::ImpactResult::None) || (projectile.area != 0) || projectile.lift ||
            projectile.pulsa || (projectile.missile != Missile::None))
        {
            battle->shots.at(active++) = projectile;
        }
        else if (std::cmp_less(battle->trail_count, battle->trails.size()))
        {
            battle->trails.at(battle->trail_count++) = projectile;
        }
    }

    battle->shot_count = active;
}

void combat::tickRecoil(Unit & unit, int elapsed)
{
    unit.recoil_pending = false;

    if (unit.recoil == 0)
    {
        return;
    }

    unit.recoil_time -= elapsed;

    if (unit.recoil_time <= 0)
    {
        finishLaunch(unit);
        unit.recoil = unit.recoil_time = 0;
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

void recoil(Unit * unit, UnitView & unitView, int bank)
{
    if (bank >= 3)
    {
        return;
    }

    const auto & times = recoilTimes(*unit, bank).at(board::heading(unit->position.facing));

    if (times.count == 0)
    {
        return;
    }

    unit->recoil_time = times.total();

    if (unit->recoil_time <= 0)
    {
        return;
    }

    unit->recoil_pending = true;
    constexpr int recoilBit = 5;
    unit->recoil = static_cast<int>(binary::bit(recoilBit + bank));

    if ((unit->flags & unit_flag::squad) == 0U)
    {
        unitView.pose_delay.at(4) = -unit->recoil_time;
    }
    else
    {
        for (int i = 0; i < board::squadMembers; i++)
        {
            unitView.pose_delay.at(i) = -unit->recoil_time - (times.count * unit->memberDelays.at(i));
        }

        unit->recoil_time += times.count * unit->memberDelays.at(4);
    }
}

/* Anti-air mounts share a running distance. Each halves the distance inherited by later
   mounts, even on a miss. */
bool mountReaches(const Weapon * weapon, const Unit * unit, int * range)
{
    if ((unit->unitType->flags & unit_type_flag::strikeCraft) != 0U)
    {
        if ((weapon->flags & weapon_flag::antiAir) != 0U)
        {
            *range /= 2;
        }
        else if (*range > combat_rules::strikeRange)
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
        const Weapon * weapon = unitWeapon(&unit, i);
        const WeaponEffect effect = weapon != nullptr ? weapon->effect() : WeaponEffect::Shot;
        const bool burst = (effect == WeaponEffect::KustomKannon) || (effect == WeaponEffect::LiftaDroppa);
        shots += burst ? combat_rules::burstLimit : 1;
    }

    return shots;
}

void observeVolley(const BattleGame & game, const Unit & unit, bool isSnapFire)
{
    const MatchState & session = game.session;

    if (isSnapFire || !isHuman(session, unit.side))
    {
        game.events(battle_event::ActionTraced{
            .site = isSnapFire ? "reserve_fire:1" : "computer_order:1",
            .unitIndex = session.unitIndex(&unit),
        });
    }
}

void faceTarget(BattleGame & game, Unit & unit, const Unit & target, bool isSnapFire)
{
    MatchState & session = game.session;
    const Position from = unit.position;
    const int direction = tileDirection(from.x, from.y, target.position.x, target.position.y, board::heading(from.facing));

    if (isSnapFire)
    {
        retainFootprint(&session, &unit, direction);
    }

    const bool rotate = direction != board::heading(unitFrame(&unit));
    unit.position.facing = board::standing(direction);

    if (((unit.unitType->flags & unit_type_flag::wide) != 0U) && !isSnapFire && (rotate || (session.turn != session.owner)))
    {
        unit.stripped = unit.unmarked_turn = false;
    }

    game.events(battle_event::UnitActed{.unitIndex = session.unitIndex(&unit), .atTarget = true});

    // Turning in place projects the squad only on a new bearing.
    // Snap Fire and hidden AI orders reposition it directly.
    if (rotate || isSnapFire || (session.turn != session.owner))
    {
        unit.arrived = false;
        scatterSquadMembers(game.session, unit, CosmeticRandom{game.rng});
    }
}

bool hasRoom(const Battle & battle, int shots)
{
    return std::cmp_less_equal(battle.shot_count + shots, battle.shots.size());
}

void cancelUndo(MatchState & session)
{
    for (Unit & unit : std::span{session.units}.first(session.count))
    {
        unit.undo.valid = false;
    }
}

void spendDetachmentUses(const Unit * left, MatchState * session, const Weapon & weapon)
{
    if ((weapon.flags & weapon_flag::groupFire) == 0U)
    {
        return;
    }

    for (int j = 0; j < session->count; j++)
    {
        Unit * other = &session->units.at(j);

        if ((other->side == left->side) && (other->detachment == left->detachment) && !other->detached)
        {
            other->uses = 0;
        }
    }
}

void finishFiring(MatchState & session, Unit & unit, int bank, bool isSnapFire)
{
    recoil(&unit, session.viewOf(unit), bank);

    if (!isSnapFire)
    {
        session.battle->bank = weaponProfile(unit, session.battle->bank).bank;
    }

    unit.flags |= unit_flag::acted;
    session.action_mode = 1;
}

} // namespace

bool fireBank(BattleGame * game, Unit * left, Unit * t, int bank, bool isSnapFire)
{
    MatchState * session = &game->session;
    Battle * battle = session->battle.get();

    if ((t->flags & unit_flag::inactive) != 0U)
    {
        return false;
    }

    /* A trailing blast can release contact while a later salvo is still
       in flight. Keep its impacts live, but restart the launch delays
       and camera tracking for the reacting gunner. */
    if (battle->phase.idle() || isSnapFire)
    {
        releaseMisses(battle);
    }

    const WeaponProfile profile = weaponProfile(*left, bank);
    bank = profile.bank;

    if (!hasRoom(*battle, shotLimit(*left, profile)))
    {
        return false;
    }

    battle->volley_start = battle->shot_count;
    observeVolley(*game, *left, isSnapFire);

    int range = combat::separation(left, t);
    const Weapon * fired = nullptr;
    const int previous = isSnapFire ? session->unitIndex(t) : left->target;
    left->target = session->unitIndex(t);

    for (int i = profile.first; i < profile.end; i++)
    {
        const Weapon * weapon = unitWeapon(left, i);

        if ((weapon == nullptr) || ((left->disabled_slots & binary::bit(i)) != 0U) || !mountReaches(weapon, t, &range))
        {
            continue;
        }

        if (fired == nullptr)
        {
            fired = weapon;
            faceTarget(*game, *left, *t, isSnapFire);
            spendWeapon(left, bank, isSnapFire);
        }

        spendDetachmentUses(left, session, *weapon);
        combat_effects::launch(game, left, t, i, previous, nullptr);
    }

    if (fired == nullptr)
    {
        return false;
    }

    game->events(battle_event::ShotFired{.unitIndex = session->unitIndex(left), .weapon = fired});

    // A misfire that destroys the gun has already set the wait for the next unit.
    if ((battle->shot_count == battle->volley_start) && !battle->phase.is(Phase::UnitDone))
    {
        battle->phase.pause(combat_rules::pauseMs);
    }

    finishFiring(*session, *left, bank, isSnapFire);
    battle->reacting = isSnapFire;

    if (session->turn == session->owner)
    {
        game->events(battle_event::AttackPending{});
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
    return ((unit.disabled_slots & binary::bit(slot)) == 0U) && weaponReaches(unitWeapon(&unit, slot), distance);
}

int mountEnd(const Unit & unit, const WeaponProfile & profile)
{
    int end = profile.first;

    while ((end < profile.end) && (((unit.disabled_slots & binary::bit(end)) != 0U) || (unitWeapon(&unit, end) != nullptr)))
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

        if (!canFireAtCell(*unitWeapon(&unit, i)))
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
    MatchState & session = game.session;
    Battle & battle = *session.battle;
    const Position from = unit.position;
    const int distance = staggeredDistance(from.x, from.y, cell.x, cell.y);
    const int count = countCellWeapons(unit, profile, distance);

    if (count == 0)
    {
        return false;
    }

    releaseMisses(&battle);

    if (!hasRoom(battle, count))
    {
        return false;
    }

    game.events(battle_event::UnitActed{.unitIndex = session.unitIndex(&unit), .atTarget = true});
    cancelUndo(session);
    battle.area_focus = cell;
    game.events(battle_event::AttackPending{});
    game.events(battle_event::AttackStarted{.unitIndex = session.unitIndex(&unit)});

    const int direction = tileDirection(from.x, from.y, cell.x, cell.y, board::heading(unitFrame(&unit)));

    if (((unit.flags & unit_flag::squad) == 0U) && turnUnit(&unit, direction, false))
    {
        battle.phase.turnToFire(bank);
        battle.turn_pending = battle.cell_order = true;
        return false;
    }

    battle.volley_start = battle.shot_count;
    spendWeapon(&unit, bank, false);
    const Weapon * first = nullptr;

    for (int i = profile.first; i < mountEnd(unit, profile); i++)
    {
        if (!canFire(unit, i, distance))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(&unit, i);
        first = first == nullptr ? weapon : first;
        spendDetachmentUses(&unit, &session, *weapon);
        combat_effects::launch(&game, &unit, nullptr, i, -1, &battle.area_focus);
    }

    game.events(battle_event::ShotFired{.unitIndex = session.unitIndex(&unit), .weapon = first});
    return true;
}

} // namespace

/* A cell order turns before spending the first eligible mount. The camera follows the
   gunner and later the scattered impact point. */
bool fireCell(BattleGame * game, Position cell)
{
    MatchState * session = &game->session;
    Battle * battle = session->battle.get();
    battle->cell_order = false;

    if (!battle->phase.idle() || battle->no_selection || (session->review != 0) || (session->turn != session->owner) ||
        (mapCell(&session->map, cell.x, cell.y) == nullptr))
    {
        return false;
    }

    Unit * left = &session->units.at(session->selected);
    const int bank = battle->bank;
    const WeaponProfile profile = weaponProfile(*left, bank);

    if (!profile.indirect || (profile.bank != battle->bank) || (left->side != session->owner))
    {
        return false;
    }

    if (fireAtCell(*game, *left, cell, bank, profile))
    {
        finishFiring(*session, *left, bank, false);
        return true;
    }

    return battle->cell_order;
}

bool fireSelected(BattleGame * game, const char * site)
{
    MatchState * session = &game->session;
    Unit * left = &session->units.at(session->selected);

    if ((left->side != session->owner) || (session->turn != session->owner) || (session->review != 0) ||
        !session->battle->phase.idle())
    {
        return false;
    }

    if ((left->uses != 0) || (left->target < 0) || ((session->units.at(left->target).flags & unit_flag::destroyed) != 0U))
    {
        chooseTarget(session, left, false);
    }

    game->events(battle_event::ActionTraced{.site = site, .unitIndex = session->unitIndex(left)});

    if ((left->target < 0) || (left->uses == 0))
    {
        game->events(battle_event::TargetMissing{});
        return false;
    }

    Battle * battle = session->battle.get();
    const Unit * target = &session->units.at(left->target);
    game->events(battle_event::UnitActed{.unitIndex = session->unitIndex(left), .atTarget = true});

    game->events(battle_event::AttackStarted{.unitIndex = session->unitIndex(left)});

    const int direction = tileDirection(
        left->position.x, left->position.y, target->position.x, target->position.y, board::heading(unitFrame(left)));

    if (((left->flags & unit_flag::squad) == 0U) && turnUnit(left, direction, false))
    {
        /* A turn consumes no ammunition. The slow phase timer retries
           the attack with the same weapon bank after each octant. */
        battle->phase.turnToFire(battle->bank);
        game->events(battle_event::AttackPending{});
        battle->turn_pending = true;
        return true;
    }

    game->events(battle_event::PanelChanged{});

    if (fireBank(game, left, &session->units.at(left->target), session->battle->bank, false))
    {
        cancelUndo(*session);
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
    int range = combat::separation(&attacker, &target);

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
            const Weapon * weapon = unitWeapon(&attacker, i);

            if ((weapon == nullptr) || ((weapon->effect() == WeaponEffect::AreaShot) && (target.altitude > 1)) ||
                (weapon->isSpecial() && (target.altitude != 0)))
            {
                continue;
            }

            if (mountReaches(weapon, &target, &range))
            {
                value += targetValue(game.session, Dice{game.rng}, &attacker, &target, i);
            }
        }

        if ((value > best.value) || ((value == best.value) && (profile.bank > best.bank)))
        {
            best = {.unit = &attacker, .value = value, .bank = profile.bank};
        }
    }
}

} // namespace

bool snapFire(BattleGame * game, Unit * target)
{
    if (((target->flags & outOfAction) != 0U) || ((target->flags & unit_flag::acted) == 0U))
    {
        return false;
    }

    target->flags &= ~unit_flag::acted;
    MatchState * session = &game->session;
    Reaction best;

    for (int i = 0; i < session->count; i++)
    {
        Unit * attacker = &session->units.at(i);

        if (!hostile(*session, attacker->side, target->side) || (attacker->snapFireShots == 0) ||
            ((attacker->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        if (!lineOfSight(&session->map,
                         target->position.x,
                         target->position.y,
                         sightHeight(*target),
                         attacker->position.x,
                         attacker->position.y,
                         sightHeight(*attacker)))
        {
            continue;
        }

        rateSnapFireBanks(*game, *target, *attacker, best);
    }

    if ((best.unit == nullptr) || !fireBank(game, best.unit, target, best.bank, true))
    {
        return false;
    }

    /* A reaction interrupts movement before the usual route-completion
       callback. The player can no longer roll the move back. */
    if (session->turn == session->owner)
    {
        cancelUndo(*session);
        session->battle->marker_time = marker_state::markerAbsent;
    }

    return true;
}
