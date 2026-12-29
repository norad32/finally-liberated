#include "battle/board/rotation.hpp"
#include "battle/units/undo.hpp"
#include "battle/weapons/firing.hpp"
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
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"

namespace
{

bool canFireAtLocation(const Weapon & weapon)
{
    return (weapon.effect() == WeaponEffect::Barrage) || (weapon.effect() == WeaponEffect::PulsaRokkit);
}

bool canFire(const Unit & unit, int weaponSlotIndex, int distance)
{
    return ((unit.disabledWeaponSlotsAndDrive & binary::bit(weaponSlotIndex)) == 0U) &&
           weaponReaches(*unitWeapon(unit, weaponSlotIndex), distance);
}

int weaponSlotEnd(const Unit & unit, const WeaponBank & profile)
{
    int end = profile.first;

    while ((end < profile.end) &&
           (((unit.disabledWeaponSlotsAndDrive & binary::bit(end)) != 0U) || (unitWeapon(unit, end) != nullptr)))
    {
        end++;
    }

    return end;
}

int countTileWeapons(const Unit & unit, const WeaponBank & profile, int distance)
{
    int count = 0;

    for (int i = profile.first; i < weaponSlotEnd(unit, profile); i++)
    {
        if (!canFire(unit, i, distance))
        {
            continue;
        }

        if (!canFireAtLocation(*unitWeapon(unit, i)))
        {
            return 0;
        }

        count++;
    }

    return count;
}

bool fireAtLocation(BattleGame & game, Unit & unit, Position tile, int bank, const WeaponBank & profile)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const Position from = unit.position;
    int distance = staggeredDistance(from, tile);
    const int count = countTileWeapons(unit, profile, distance);

    if (count == 0)
    {
        return false;
    }

    releaseMisses(battle);

    if (!gunnery::hasRoom(battle, count))
    {
        return false;
    }

    game.events(battle_event::UnitActed{.unitIndex = battlefield.unitIndex(unit), .atTarget = true});
    cancelUndo(battlefield);
    battle.areaFocus = tile;
    game.events(battle_event::AttackPending{});
    game.events(battle_event::AttackStarted{.unitIndex = battlefield.unitIndex(unit)});

    const int direction = tileDirection(from.x, from.y, tile.x, tile.y, board::facing(unitFrame(unit)));

    if (rotateUnit(unit, direction, false))
    {
        battle.activity.rotateToFire(bank);
        battle.rotationPending = battle.locationOrder = true;
        return false;
    }

    if ((unit.flags & unit_flag::inForceBubble) != 0U)
    {
        unit.flags &= ~unit_flag::inForceBubble;
        battle.areaFocus = from;
        distance = 0;

        if (countTileWeapons(unit, profile, distance) == 0)
        {
            return false;
        }
    }

    battle.volleyStart = battle.shotCount;
    battle.impactForgotten = false;
    gunnery::spendWeapon(unit, bank, false);
    const Weapon * first = nullptr;

    for (int i = profile.first; i < weaponSlotEnd(unit, profile); i++)
    {
        if (!canFire(unit, i, distance))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);
        first = first == nullptr ? weapon : first;
        gunnery::spendDetachmentShots(unit, battlefield, *weapon);
        weapon::launch(game, unit, nullptr, i, -1, &battle.areaFocus);
    }

    game.events(battle_event::ShotFired{.unitIndex = battlefield.unitIndex(unit), .weapon = first});
    return true;
}

} // namespace

bool fireAtLocation(BattleGame & game, Position tile)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    battle->locationOrder = false;

    if (!battle->activity.idle() || battle->noSelection || (battlefield.review != 0) ||
        (battlefield.currentPlayer != battlefield.viewer) || (mapTile(battlefield.map, tile.x, tile.y) == nullptr))
    {
        return false;
    }

    Unit & attacker = battlefield.units.at(battlefield.selected);
    const int bank = battle->bank;
    const WeaponBank profile = weaponBank(attacker, bank);

    if (!profile.indirect || (profile.bank != battle->bank) || (attacker.armyIndex != battlefield.viewer))
    {
        return false;
    }

    if (fireAtLocation(game, attacker, tile, bank, profile))
    {
        gunnery::finishFiring(game, attacker, bank, false);
        return true;
    }

    return battle->locationOrder;
}
