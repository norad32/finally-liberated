#pragma once

#include "fl/runtime.hpp"

struct BattleGame;
struct Projectile;
struct Unit;

// Shared by Barrage, Warp and Vortex Missiles.
namespace missile
{

void launch(BattleGame & game, const Unit & unit, Projectile & shot);
[[nodiscard]] int rollPayload(Dice dice);

} // namespace missile
