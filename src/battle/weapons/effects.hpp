#pragma once

struct BattleGame;
struct Projectile;
struct Unit;
struct Weapon;

// One file for each effect. launch.cpp chooses between them.
namespace weapon_effects
{

void fireShot(BattleGame & game, const Unit & unit, Unit & target, int slot, Projectile & shot);
void landShot(BattleGame & game, const Projectile & shot);

void fireAreaShot(BattleGame & game, const Unit & unit, const Unit * target, int slot, Projectile & shot);

// Returns false if the target is too close.
[[nodiscard]] bool launchPulsaRokkit(BattleGame & game, Unit & unit, Projectile & shot);

void launchBarrage(BattleGame & game, const Unit & unit, Projectile & shot);
// Returns true if the missile flies on to another tile.
[[nodiscard]] bool landBarrage(BattleGame & game, Projectile & shot);

void launchWarp(BattleGame & game, const Unit & unit, Projectile & shot);
void landWarp(BattleGame & game, const Projectile & shot);

void launchVortex(BattleGame & game, const Unit & unit, Projectile & shot);

// The type of the unit's previous target decides whether the beam holds. -1 uses the new target.
void fireLifta(BattleGame & game, const Unit * left, Unit * t, const Weapon * weapon, int previous);
// Returns false once the victim has landed.
[[nodiscard]] bool dropVictim(BattleGame & game, Projectile * projectile, int elapsed);

void fireKustom(BattleGame & game, Unit * left, Unit * target, const Weapon * weapon);

} // namespace weapon_effects
