#pragma once

#include "fl/battle/effects.hpp"

struct Game;
struct Unit;
struct Weapon;

namespace combat
{

struct Point;

// Moves the point to where the shot ends.
[[nodiscard]] ImpactResult impact(Game & game, const Unit * attacker, Unit * target, const Weapon * weapon, Point & point);
bool absorbDamage(Game & game, Unit * target, int damage);

} // namespace combat
