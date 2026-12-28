#pragma once

#include "fl/battle/geometry.hpp"

struct Projectile;
struct Battlefield;
struct Map;
struct Unit;

namespace weapon
{

[[nodiscard]] Pixel weaponSlotOffset(const Unit & unit, int weaponSlotIndex, int direction);
[[nodiscard]] int weaponSlotHeight(const Unit & unit, int weaponSlotIndex);
[[nodiscard]] Pixel muzzle(const Map & map, const Unit & unit, int weaponSlotIndex, int direction);

[[nodiscard]] int shotCount(const Unit & unit, int weaponSlotIndex);
void project(const Battlefield & battlefield, const Unit & attacker, int weaponSlotIndex, Projectile & shot, Pixel aim);

[[nodiscard]] Pixel aimAtUnit(const Battlefield & battlefield, const Unit & target, Position tile);

} // namespace weapon
