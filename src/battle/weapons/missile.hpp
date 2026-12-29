#pragma once

#include "fl/runtime.hpp"

struct BattleGame;
struct Projectile;
struct Unit;

namespace weapon
{

void launchMissile(BattleGame & game, const Unit & unit, Projectile & shot);
[[nodiscard]] int rollPayload(Dice dice);

} // namespace weapon
