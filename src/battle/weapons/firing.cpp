#include "battle/weapons/firing.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/board/rotation.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/separation.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/units/undo.hpp"
#include "battle/weapons/gunnery.hpp"
#include "battle/weapons/launch.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"

namespace
{

int shotLimit(const Unit & unit, const WeaponBank & profile)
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

    if (isSnapFire || !isHuman(battlefield, unit.armyIndex))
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
    const int direction = tileDirection(from.x, from.y, target.position.x, target.position.y, board::facing(from.facing));

    if (isSnapFire)
    {
        retainFootprint(battlefield, unit, direction);
    }

    const bool rotate = direction != board::facing(unitFrame(unit));
    unit.position.facing = board::standing(direction);

    if (unit.unitType->isWide() && !isSnapFire && (rotate || (battlefield.currentPlayer != battlefield.viewer)))
    {
        unit.stripped = unit.unmarkedRotation = false;
    }

    game.events(battle_event::UnitActed{.unitIndex = battlefield.unitIndex(unit), .atTarget = true});

    // Turning in place projects the squad only on a new bearing.
    // Snap Fire and hidden AI orders reposition it directly.
    if (rotate || isSnapFire || (battlefield.currentPlayer != battlefield.viewer))
    {
        unit.arrived = false;
        positionSquadMembers(game, unit);
    }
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

    /* A trailing blast can release contact while a later volley is still
       in flight. Keep its impacts live, but restart the launch delays
       and camera tracking for the reacting gunner. */
    if (battle->activity.idle() || isSnapFire)
    {
        releaseMisses(*battle);
    }

    const WeaponBank profile = weaponBank(attacker, bank);
    bank = profile.bank;

    if (!gunnery::hasRoom(*battle, shotLimit(attacker, profile)))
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
    const bool inForceBubble = (attacker.flags & unit_flag::inForceBubble) != 0U;
    Unit & victim = inForceBubble ? attacker : target;

    for (int i = profile.first; i < profile.end; i++)
    {
        const Weapon * weapon = unitWeapon(attacker, i);
        range = inForceBubble ? 0 : range;

        if ((weapon == nullptr) || ((attacker.disabledWeaponSlotsAndDrive & binary::bit(i)) != 0U) ||
            !gunnery::weaponSlotReaches(*weapon, target, &range))
        {
            continue;
        }

        if (fired == nullptr)
        {
            fired = weapon;
            faceTarget(game, attacker, target, isSnapFire);
            gunnery::spendWeapon(attacker, bank, isSnapFire);
        }

        gunnery::spendDetachmentShots(attacker, battlefield, *weapon);

        // As in the original, a Bubble Chukka wastes its phase on infantry.
        if ((weapon->effect() == WeaponEffect::BubbleChukka) && target.unitType->isInfantry())
        {
            return false;
        }

        weapon::launch(game, attacker, &victim, i, previous, nullptr);
    }

    attacker.flags &= ~unit_flag::inForceBubble;

    if (fired == nullptr)
    {
        return false;
    }

    game.events(battle_event::ShotFired{.unitIndex = battlefield.unitIndex(attacker), .weapon = fired});

    // A misfire that destroys the gun has already set the wait for the next unit.
    if ((battle->shotCount == battle->volleyStart) && !battle->activity.is(BattleActivity::UnitDone))
    {
        battle->activity.pause(combat::pauseMs);
    }

    gunnery::finishFiring(game, attacker, bank, isSnapFire);
    battle->reacting = isSnapFire;

    if (battlefield.currentPlayer == battlefield.viewer)
    {
        game.events(battle_event::AttackPending{});
    }

    return true;
}

bool fireSelected(BattleGame & game, const char * site)
{
    Battlefield & battlefield = game.battlefield;
    Unit & attacker = battlefield.units.at(battlefield.selected);

    if ((attacker.armyIndex != battlefield.viewer) || (battlefield.currentPlayer != battlefield.viewer) ||
        (battlefield.review != 0) || !battlefield.battle->activity.idle())
    {
        return false;
    }

    if ((attacker.shotsRemaining != 0) || (attacker.target < 0) || battlefield.units.at(attacker.target).isDestroyed())
    {
        chooseTarget(battlefield, attacker, false);
    }

    game.events(battle_event::ActionTraced{.site = site, .unitIndex = battlefield.unitIndex(attacker)});

    if ((attacker.target < 0) || (attacker.shotsRemaining == 0))
    {
        game.events(battle_event::TargetMissing{});
        return false;
    }

    Battle * battle = battlefield.battle.get();
    const Unit & target = battlefield.units.at(attacker.target);
    game.events(battle_event::UnitActed{.unitIndex = battlefield.unitIndex(attacker), .atTarget = true});

    game.events(battle_event::AttackStarted{.unitIndex = battlefield.unitIndex(attacker)});

    const int direction = tileDirection(
        attacker.position.x, attacker.position.y, target.position.x, target.position.y, board::facing(unitFrame(attacker)));

    if (rotateUnit(attacker, direction, false))
    {
        /* A rotation consumes no ammunition. The slow activity timer retries
           the attack with the same weapon bank after each octant. */
        battle->activity.rotateToFire(battle->bank);
        game.events(battle_event::AttackPending{});
        battle->rotationPending = true;
        battle->locationOrder = false;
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
