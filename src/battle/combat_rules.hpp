#pragma once

#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"

namespace combat_rules
{

inline constexpr int lossThreshold = 25;
inline constexpr unsigned specialTrait = 8U;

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
