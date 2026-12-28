#pragma once

#include "battle/board/occupancy.hpp"
#include "fl/battle/grid.hpp"
#include <array>

struct Battlefield;
struct Unit;

namespace route_flag
{

inline constexpr int blocked = 254;
inline constexpr int impassable = 255;

} // namespace route_flag

namespace routes
{

/* Search order also breaks ties when tracing equal-cost routes. */
inline constexpr std::array<int, 8> facings = {{7, 1, 3, 5, 6, 0, 2, 4}};

struct Step
{
    Position from{};
    Position to{};
    int direction{-1};
    Occupancy mode{Occupancy::Live};
    bool originMarked{true};
};

[[nodiscard]] Step toward(Position from, int direction, Occupancy mode, bool originMarked = true);
[[nodiscard]] int
movementCost(const Battlefield & battlefield, const Unit & unit, const Step & step, const Unit ** blocker = nullptr);

} // namespace routes

int placementCost(const Battlefield & battlefield, const Unit & unit, int x, int y, bool check);
int stepCost(const Battlefield & battlefield,
             const Unit & unit,
             int x,
             int y,
             int direction,
             bool check,
             const Unit ** blocker = nullptr);
bool canLand(const Battlefield & battlefield, const Unit & unit, int x, int y, int direction);
bool canDisembark(const Battlefield & battlefield, const Unit & unit, Position from, int x, int y, int facing);
