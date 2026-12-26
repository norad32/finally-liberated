#pragma once

#include "fl/runtime.hpp"
#include <array>
#include <cstdint>
#include <optional>

struct Cell;
struct Unit;
struct Weapon;

struct CloseCombatScore
{
    int score;
    unsigned traits;
};

[[nodiscard]] CloseCombatScore closeCombatRating(const Unit * unit);
// Without dice, this is the estimate used by the AI player.
void resolveCloseCombat(const Unit * left,
                        const Unit * right,
                        std::optional<Dice> dice,
                        std::array<CloseCombatScore, 2> & result);
[[nodiscard]] int closeCombatValue(const Unit * left, const Unit * right);
[[nodiscard]] int16_t chargeLoss(int16_t losses, const Unit * unit, int mode);
[[nodiscard]] int lossPercent(int losses, int baseline);
[[nodiscard]] int lossPenalty(int percent);
[[nodiscard]] int coverValue(const Cell * cell);
[[nodiscard]] bool weaponReaches(const Weapon * weapon, int distance);
