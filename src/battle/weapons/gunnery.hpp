#pragma once

struct Battle;
struct BattleGame;
struct Battlefield;
struct Unit;
struct Weapon;

namespace gunnery
{

[[nodiscard]] bool weaponSlotReaches(const Weapon & weapon, const Unit & unit, int * range);
[[nodiscard]] bool hasRoom(const Battle & battle, int shots);
void spendWeapon(Unit & unit, int bank, bool isSnapFire);
void spendDetachmentShots(const Unit & attacker, Battlefield & battlefield, const Weapon & weapon);
void finishFiring(BattleGame & game, Unit & unit, int bank, bool isSnapFire);

} // namespace gunnery
