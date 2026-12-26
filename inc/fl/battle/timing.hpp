#pragma once

#include "fl/battle/effects.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>

template <size_t Frames>
struct FrameTimes
{
    std::array<int, Frames> ms{};
    int count{};
};

struct MissileTiming
{
    int key{};
    std::array<FrameTimes<missile_art::missileFrames>, record_size::directions> flight{};
};

// Loaded from the artwork. In the original, animations decide when a shot lands or a unit arrives.
struct BattleTiming
{
    std::array<MissileTiming, missile_art::missileSheets> missiles{};
};
