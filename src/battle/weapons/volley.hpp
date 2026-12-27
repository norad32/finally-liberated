#pragma once

#include "battle/geometry.hpp"

struct Projectile;
struct Session;
struct Unit;

// Shared by ordinary shots and area shots.
namespace volley
{

[[nodiscard]] int shotCount(const Unit & unit, int slot);
void project(const Session & session, const Unit & left, int slot, Projectile & shot, combat::Point aim);

} // namespace volley
