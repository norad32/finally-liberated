#pragma once

#include "fl/battle/geometry.hpp"

struct Projectile;
struct Battlefield;
struct Map;
struct Unit;

// Shared by ordinary shots and area shots.
namespace weapon
{

// From the middle of the tile to the weapon mount, in pixels. The height is taken off y.
[[nodiscard]] Pixel mountOffset(const Unit & unit, int slot, int direction);
[[nodiscard]] int mountHeight(const Unit & unit, int slot);
// Where the weapon is on the map.
[[nodiscard]] Pixel muzzle(const Map & map, const Unit & unit, int slot, int direction);

[[nodiscard]] int shotCount(const Unit & unit, int slot);
void project(const Battlefield & battlefield, const Unit & attacker, int slot, Projectile & shot, Pixel aim);

// Where a shot at this tile meets the unit.
[[nodiscard]] Pixel aimAtUnit(const Battlefield & battlefield, const Unit & target, Position tile);

} // namespace weapon
