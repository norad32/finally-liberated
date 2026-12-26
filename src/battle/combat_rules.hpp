#pragma once

#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"

namespace combat_rules
{

inline constexpr unsigned effectMask = 0x4000000fU;
inline constexpr int burstEffect = 0x4000000b;
inline constexpr int beamEffect = 0x4000000d;
inline constexpr unsigned pulseMask = 0x8000000f;
inline constexpr unsigned pulseEffect = 0x80000000;
inline constexpr unsigned classMask = 0xe0000000U;
inline constexpr int indirectClass = 0x20000000;
inline constexpr unsigned specialClass = 0x80000000U;

inline constexpr unsigned singleShot = 0x4000U;
inline constexpr unsigned retreating = 0x10U;
inline constexpr unsigned driveDisabled = 0x8000U;
inline constexpr unsigned acted = 0x800000U;
inline constexpr int titan = 7;
inline constexpr unsigned specialTrait = 8U;

inline constexpr int shortRange = 5;
inline constexpr int shortSpan = 40;
inline constexpr int outerCells = 24;
inline constexpr int burstLimit = 10;
inline constexpr int trailLimit = 32;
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
