#pragma once

#include "battle/occupancy.hpp"
#include <array>

struct MatchState;
struct Unit;

namespace route_flag
{

inline constexpr int blocked = 254;
inline constexpr int impassable = 255;

} // namespace route_flag

namespace routes
{

/* Search order also breaks ties when tracing equal-cost routes. */
inline constexpr std::array<int, 8> headings = {{7, 1, 3, 5, 6, 0, 2, 4}};

// The cost of a step from a tile, or of the tile itself if the direction is negative.
[[nodiscard]] int price(const MatchState * session, const Unit * unit, int x, int y, int d, Occupancy mode, bool originMarked);

} // namespace routes
