#pragma once

#include "fl/runtime.hpp"

struct BattleGame;
struct Projectile;
struct Unit;

// Shared by Barrage, Warp and Vortex Missiles.
namespace weapon
{

void launchMissile(BattleGame & game, const Unit & unit, Projectile & shot);
[[nodiscard]] int rollPayload(Dice dice);

} // namespace weapon
