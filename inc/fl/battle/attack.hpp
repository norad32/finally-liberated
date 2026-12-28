#pragma once

struct Battlefield;
struct Unit;
struct Weapon;

struct CloseCombatScore
{
    int score;
    unsigned traits;
};

int hitChance(const Battlefield & battlefield, const Unit & attacker, const Unit & target, int weaponSlotIndex);

namespace combat
{

// Call once the recoil has ended. It uses up launchers that hold a single shot.
void finishLaunch(Unit & unit);

} // namespace combat

[[nodiscard]] CloseCombatScore closeCombatRating(const Unit & unit);
[[nodiscard]] int lossPercent(int losses, int baseline);
[[nodiscard]] bool weaponReaches(const Weapon & weapon, int distance);
