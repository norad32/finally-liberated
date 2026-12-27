#pragma once

#include "fl/battle/geometry.hpp"

struct Projectile;
struct MatchState;
struct Unit;

// Shared by ordinary shots and area shots.
namespace volley
{

// From the middle of the tile to the weapon mount, in pixels. The height is taken off y.
[[nodiscard]] combat::Point mountOffset(const Unit & unit, int slot, int direction);

[[nodiscard]] int shotCount(const Unit & unit, int slot);
void project(const MatchState & session, const Unit & left, int slot, Projectile & shot, combat::Point aim);

} // namespace volley
