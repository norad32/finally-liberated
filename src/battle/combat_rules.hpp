#pragma once

#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"

namespace combat_rules
{

inline constexpr unsigned specialTrait = 8U;

inline constexpr int strikeRange = 5;
inline constexpr int shortSpan = 40;
inline constexpr int outerCells = 24;
inline constexpr int burstLimit = 10;
inline constexpr int lossThreshold = 25;

inline constexpr int pauseMs = 750;
inline constexpr int smokeCycles = 20;
inline constexpr int missileRise = 24;

[[nodiscard]] inline int survivors(const Unit * unit)
{
    int n = 0;

    for (int i = 0; i < board::squadMembers; i++)
    {
        n += static_cast<int>(unit->rolls.at(i) != 0);
    }

    return n;
}

} // namespace combat_rules
