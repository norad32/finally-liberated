#pragma once

#include "fl/battle/effects.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <list>
#include <numeric>
#include <span>

struct UnitType;

template <size_t Frames>
struct FrameTimes
{
    std::array<int, Frames> ms{};
    int count{};

    [[nodiscard]] int total() const
    {
        const auto used = std::span{ms}.first(static_cast<size_t>(count));
        return std::accumulate(used.begin(), used.end(), 0);
    }
};

struct MissileTiming
{
    int key{};
    std::array<FrameTimes<missile_art::missileFrames>, record_size::directions> flight{};
};

struct UnitTiming
{
    static constexpr size_t actionFrames = 8;
    using Directions = std::array<FrameTimes<actionFrames>, record_size::directions>;
    const UnitType * unitType{};
    std::array<Directions, 3> recoil{};
    std::array<Directions, 2> coveredRecoil{};
    std::array<Directions, 2> closeCombat{}; // The second one is for units in cover.
};

// Loaded from the artwork. In the original, animations decide when a shot lands or a unit arrives.
struct BattleTiming
{
    std::array<MissileTiming, missile_art::missileSheets> missiles{};
    std::list<UnitTiming> units;
};
