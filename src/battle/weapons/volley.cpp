#include "battle/weapons/volley.hpp"
#include "battle/combat/deflector_shield.hpp"
#include "battle/combat/flight.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"

Pixel weapon::weaponSlotOffset(const Unit & unit, int weaponSlotIndex, int direction)
{
    const auto & detachmentRecordOffset = unit.unitType->offsets.at(weaponSlotIndex);
    const Pixel offset = combat::project(direction, {.x = detachmentRecordOffset.front(), .y = detachmentRecordOffset.at(1)});
    return {.x = offset.x, .y = offset.y - detachmentRecordOffset.at(2)};
}

int weapon::weaponSlotHeight(const Unit & unit, int weaponSlotIndex)
{
    return unit.unitType->offsets.at(weaponSlotIndex).at(2);
}

Pixel weapon::muzzle(const Map & map, const Unit & unit, int weaponSlotIndex, int direction)
{
    const Pixel origin = combat::tilePoint(map, unit.position);
    const Pixel offset = weaponSlotOffset(unit, weaponSlotIndex, direction);
    return {.x = origin.x + offset.x, .y = origin.y + offset.y};
}

Pixel weapon::aimAtUnit(const Battlefield & battlefield, const Unit & target, Position tile)
{
    Pixel aim = combat::tilePoint(battlefield.map, tile);
    aim.y -= target.altitude;

    if (target.isSquad())
    {
        const Pixel offset = memberOffset(target, board::squadLeader);
        aim.x += offset.x;
        aim.y += offset.y;
    }

    return aim;
}

int weapon::shotCount(const Unit & unit, int weaponSlotIndex)
{
    return unit.isTitan() ? unit.quantity.at(weaponSlotIndex) : unit.unitType->weaponsInSlot.at(weaponSlotIndex);
}

void weapon::project(const Battlefield & battlefield, const Unit & attacker, int weaponSlotIndex, Projectile & shot, Pixel aim)
{
    /* Fire from the displayed anchor. Unlike the impact marker, a plane above a flat tile set
       has no slope bias. */
    const bool flyer = attacker.isFlyer();
    Pixel anchor{
        .x = attacker.position.x * board::tilePixels,
        .y = (flyer ? groundY(battlefield.map, attacker.position) : screenY(battlefield.map, attacker.position)) -
             attacker.altitude,
    };

    if (attacker.isSquad())
    {
        const Pixel offset = memberOffset(attacker, board::squadLeader);
        anchor.x += offset.x;
        anchor.y += offset.y;
    }

    const Pixel offset = weaponSlotOffset(attacker, weaponSlotIndex, board::facing(attacker.position.facing));
    const Pixel muzzle{.x = anchor.x + offset.x, .y = anchor.y + offset.y};
    const int angle = board::pointDirection(aim.x - anchor.x, aim.y - anchor.y);
    const int span = combat::longestSide(muzzle, aim);
    Flight & flight = shot.flight;
    flight.x = muzzle.x;
    flight.y = muzzle.y;
    flight.height = weaponSlotHeight(attacker, weaponSlotIndex);

    if ((shot.result == combat::ImpactResult::None) && (shot.area == 0) &&
        ((shot.weapon->flags & weapon_flag::minimumRange) == 0U))
    {
        aim = combat::extendRay(battlefield.map, muzzle, aim);
    }

    weapon::fly(*battlefield.battle, shot, angle, aim.x, aim.y, span);

    if (shot.redirected)
    {
        shot.target = combat::deflectorShieldSource(battlefield, shot.tile, attacker.target);
    }
}
