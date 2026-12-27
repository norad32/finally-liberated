#pragma once

struct BattleGame;
struct Projectile;
struct Unit;
struct Weapon;

// One file for each effect. launch.cpp and landing.cpp choose between them.
namespace weapon
{

void fireShot(BattleGame & game, const Unit & unit, Unit & target, int slot, Projectile & shot);
void landShot(BattleGame & game, const Projectile & shot);

void fireAreaShot(BattleGame & game, const Unit & unit, const Unit * target, int slot, Projectile & shot);
void landAreaShot(BattleGame & game, const Projectile & shot);

// Returns false if the target is too close.
[[nodiscard]] bool launchPulsaRokkit(BattleGame & game, Unit & unit, Projectile & shot);
void landPulsaRokkit(BattleGame & game, const Projectile & shot);

// Returns false if the rocket is a dud.
[[nodiscard]] bool launchDestroyerRocket(BattleGame & game, const Unit & unit, Projectile & shot);
void landDestroyerRocket(BattleGame & game, const Projectile & shot);

void launchBarrage(BattleGame & game, const Unit & unit, Projectile & shot);
// Returns true if the missile flies on to another tile.
[[nodiscard]] bool landBarrage(BattleGame & game, Projectile & shot);

void launchWarp(BattleGame & game, const Unit & unit, Projectile & shot);
void landWarp(BattleGame & game, const Projectile & shot);

void launchVortex(BattleGame & game, const Unit & unit, Projectile & shot);
void landVortex(BattleGame & game, const Projectile & shot);

// The type of the unit's previous target decides whether the beam holds. -1 uses the new target.
void fireLifta(BattleGame & game, const Unit & attacker, Unit & victim, const Weapon & weapon, int previous);
// Returns false once the victim has landed.
[[nodiscard]] bool dropVictim(BattleGame & game, Projectile & projectile, int elapsed);

// Only the launch has an effect. The shot itself is just for show.
void fireChukka(BattleGame & game, const Unit & attacker, Unit & target, int slot, Projectile & shot);

void fireFlame(const BattleGame & game, const Unit & attacker, Projectile & shot);
// Returns true while the flame goes on to the next tile.
[[nodiscard]] bool landFlame(BattleGame & game, Projectile & shot);
void advanceFires(BattleGame & game, int elapsed);

void fireTower(BattleGame & game, const Unit & tower, Unit & target, const Weapon & weapon);
// The shot leaves the tower after a wait.
void dischargeTower(BattleGame & game, const Projectile & shot);
void landTowerShot(BattleGame & game, const Projectile & shot);
void advanceSparks(BattleGame & game, int elapsed);

void fireKustom(BattleGame & game, Unit & attacker, Unit & target, const Weapon & weapon);

} // namespace weapon
