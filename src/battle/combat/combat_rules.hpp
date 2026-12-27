#pragma once

#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstdint>
#include <optional>

struct Cell;
struct CloseCombatScore;
struct Unit;

namespace combat_rules
{

inline constexpr unsigned specialTrait = 8U;

inline constexpr int strikeRange = 5;
inline constexpr int shortSpan = 40;
inline constexpr int outerCells = 24;
inline constexpr int burstLimit = 10;
inline constexpr int lossThreshold = 25;

inline constexpr int pauseMs = 750;
inline constexpr int missileRise = 24;

[[nodiscard]] inline int survivors(const Unit * unit)
{
    int n = 0;

    for (int i = 0; i < board::squadMembers; i++)
    {
        n += static_cast<int>(unit->isAlive(i));
    }

    return n;
}

} // namespace combat_rules

// Pass std::nullopt for the AI's estimate.
void resolveCloseCombat(const Unit * left,
                        const Unit * right,
                        std::optional<Dice> dice,
                        std::array<CloseCombatScore, 2> & result);
[[nodiscard]] int closeCombatValue(const Unit * left, const Unit * right);
[[nodiscard]] int16_t chargeLoss(int16_t losses, const Unit * unit, int mode);
[[nodiscard]] int lossPenalty(int percent);
[[nodiscard]] int coverValue(const Cell * cell);
