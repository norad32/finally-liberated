#pragma once

#include "fl/runtime.hpp"

struct Game;
struct Projectile;
struct Unit;

// Shared by Barrage, Warp and Vortex Missiles.
namespace missile
{

void launch(Game & game, const Unit & unit, Projectile & shot);
[[nodiscard]] int rollPayload(Dice dice);

} // namespace missile
