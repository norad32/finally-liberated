#include "battle/board/rotation.hpp"
#include "battle/units/undo.hpp"
#include "battle/weapons/firing.hpp"
#include "battle/weapons/gunnery.hpp"
#include "battle/weapons/launch.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"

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

    if (!gunnery::hasRoom(battle, count))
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
    gunnery::spendWeapon(unit, bank, false);
    const Weapon * first = nullptr;

    for (int i = profile.first; i < mountEnd(unit, profile); i++)
    {
        if (!canFire(unit, i, distance))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);
        first = first == nullptr ? weapon : first;
        gunnery::spendDetachmentUses(unit, battlefield, *weapon);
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
        gunnery::finishFiring(battlefield, attacker, bank, false);
        return true;
    }

    return battle->cellOrder;
}
