#pragma once

struct BattleGame;
struct Projectile;
struct Unit;
struct Weapon;

namespace weapon
{

void fireShot(BattleGame & game, const Unit & unit, Unit & target, int weaponSlotIndex, Projectile & shot);
void landShot(BattleGame & game, const Projectile & shot);

void fireBarrage(BattleGame & game, const Unit & unit, const Unit * target, int weaponSlotIndex, Projectile & shot);
void landBarrage(BattleGame & game, const Projectile & shot);

[[nodiscard]] bool launchPulsaRokkit(BattleGame & game, Unit & unit, Projectile & shot);
void landPulsaRokkit(BattleGame & game, const Projectile & shot);

[[nodiscard]] bool launchDestruktorRokkit(BattleGame & game, const Unit & unit, Projectile & shot);
void landDestruktorRokkit(BattleGame & game, const Projectile & shot);

void launchBarrageMissile(BattleGame & game, const Unit & unit, Projectile & shot);
[[nodiscard]] bool landBarrageMissile(BattleGame & game, Projectile & shot);

void launchWarp(BattleGame & game, const Unit & unit, Projectile & shot);
void landWarp(BattleGame & game, const Projectile & shot);

void launchVortex(BattleGame & game, const Unit & unit, Projectile & shot);
void landVortex(BattleGame & game, const Projectile & shot);

// The type of the unit's previous target decides whether the beam holds. -1 uses the new target.
void fireLifta(BattleGame & game, const Unit & attacker, Unit & victim, const Weapon & weapon, int previous);
[[nodiscard]] bool dropVictim(BattleGame & game, Projectile & projectile, int elapsed);

void fireChukka(BattleGame & game, const Unit & attacker, Unit & target, int weaponSlotIndex, Projectile & shot);

void fireFlame(const BattleGame & game, const Unit & attacker, Projectile & shot);
[[nodiscard]] bool landFlame(BattleGame & game, Projectile & shot);
void advanceFires(BattleGame & game, int elapsed);

void fireTower(BattleGame & game, const Unit & tower, Unit & target, const Weapon & weapon);
void dischargeTower(BattleGame & game, const Projectile & shot);
void landTowerShot(BattleGame & game, const Projectile & shot);
void advanceSparks(BattleGame & game, int elapsed);

void fireKustom(BattleGame & game, Unit & attacker, Unit & target, const Weapon & weapon);

} // namespace weapon
