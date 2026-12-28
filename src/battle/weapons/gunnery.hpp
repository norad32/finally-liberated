#pragma once

struct Battle;
struct Battlefield;
struct Unit;
struct Weapon;

// Shared by shots at units, shots at tiles and Snap Fire.
namespace gunnery
{

// Every anti-air weapon halves the range to an aircraft, also for the weapons after it.
[[nodiscard]] bool mountReaches(const Weapon & weapon, const Unit & unit, int * range);
[[nodiscard]] bool hasRoom(const Battle & battle, int shots);
void spendWeapon(Unit & unit, int bank, bool isSnapFire);
void spendDetachmentUses(const Unit & attacker, Battlefield & battlefield, const Weapon & weapon);
void finishFiring(Battlefield & battlefield, Unit & unit, int bank, bool isSnapFire);

} // namespace gunnery
