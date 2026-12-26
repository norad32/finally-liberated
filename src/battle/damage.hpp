#pragma once

#include <cstdint>

struct Game;
struct Unit;
struct Weapon;

namespace combat
{

struct Point;

// Projectile::hits stores these values too. Above one it counts the hits on a squad.
enum class ImpactResult : int8_t
{
    Deflected = -3,
    Intercepted = -2,
    Stopped = -1,
    Penetrated = 1,
};

// Moves the point to where the shot ends.
[[nodiscard]] ImpactResult impact(Game & game, const Unit * attacker, Unit * target, const Weapon * weapon, Point & point);
bool absorbDamage(Game & game, Unit * target, int damage);

} // namespace combat
