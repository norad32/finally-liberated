#pragma once

#include "fl/battle/effects.hpp"

struct BattleGame;
struct Unit;
struct Weapon;

namespace combat
{

struct Point;

// Moves the point to where the shot ends.
[[nodiscard]] ImpactResult
impact(BattleGame & game, const Unit * attacker, Unit * target, const Weapon * weapon, Point & point);
bool absorbDamage(BattleGame & game, Unit * target, int damage);

} // namespace combat

namespace combat_effects
{

bool shieldHit(BattleGame * game, Unit * unit, const Weapon * weapon, bool apply);

} // namespace combat_effects
