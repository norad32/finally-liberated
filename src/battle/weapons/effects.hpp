#pragma once

struct Game;
struct Projectile;
struct Unit;
struct Weapon;

// One file for each effect. launch.cpp chooses between them.
namespace weapon_effects
{

void fireShot(Game & game, const Unit & unit, Unit & target, int slot, Projectile & shot);
void landShot(Game & game, const Projectile & shot);

void fireAreaShot(Game & game, const Unit & unit, const Unit * target, int slot, Projectile & shot);

// Returns false if the target is too close.
[[nodiscard]] bool launchPulsaRokkit(Game & game, Unit & unit, Projectile & shot);

void launchBarrage(Game & game, const Unit & unit, Projectile & shot);
// Returns true if the missile flies on to another tile.
[[nodiscard]] bool landBarrage(Game & game, Projectile & shot);

void launchWarp(Game & game, const Unit & unit, Projectile & shot);
void landWarp(Game & game, const Projectile & shot);

void launchVortex(Game & game, const Unit & unit, Projectile & shot);

// The type of the unit's previous target decides whether the beam holds. -1 uses the new target.
void fireLifta(Game & game, const Unit * left, Unit * t, const Weapon * weapon, int previous);
// Returns false once the victim has landed.
[[nodiscard]] bool dropVictim(Game & game, Projectile * projectile, int elapsed);

void fireKustom(Game & game, Unit * left, Unit * target, const Weapon * weapon);

} // namespace weapon_effects
