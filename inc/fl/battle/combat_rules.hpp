#pragma once

#include <array>
#include <cstdint>

struct Cell;
struct Random;
struct Unit;
struct Weapon;

struct CloseCombatScore
{
    int score;
    unsigned traits;
};

[[nodiscard]] CloseCombatScore closeCombatRating(const Unit * unit);
// A null RNG requests the estimate used by the computer player.
void resolveCloseCombat(const Unit * left, const Unit * right, Random * rng, std::array<CloseCombatScore, 2> & result);
[[nodiscard]] int closeCombatValue(const Unit * left, const Unit * right);
[[nodiscard]] int16_t chargeLoss(int16_t losses, const Unit * unit, int mode);
[[nodiscard]] int lossPercent(int losses, int baseline);
[[nodiscard]] int lossPenalty(int percent);
[[nodiscard]] int coverValue(const Cell * cell);
[[nodiscard]] bool weaponReaches(const Weapon * weapon, int distance);
