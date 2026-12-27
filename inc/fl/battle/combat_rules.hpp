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
[[nodiscard]] int lossPercent(int losses, int baseline);
[[nodiscard]] bool weaponReaches(const Weapon * weapon, int distance);
