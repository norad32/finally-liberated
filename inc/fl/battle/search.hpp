#pragma once

#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include <array>
#include <cstdint>

struct UnitRating
{
    int action{};
    int score{};
};

struct SearchWorkspace
{
    storage::Buffer<uint8_t> routeCosts;
    storage::Buffer<uint8_t> influence;
    int pressure{};
    RouteHeap heap{};
    std::array<UnitRating, game_limits::maxUnits> ratings{};
};
