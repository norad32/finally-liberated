#pragma once

#include "fl/io/record_size.hpp"
#include <cstddef>

namespace map_limits
{

inline constexpr size_t detachmentSlots = 16;
inline constexpr size_t leaderBytes = 57;
inline constexpr size_t maxColumns = 128;
inline constexpr size_t objectiveSlots = 16;
inline constexpr size_t regionTextBytes = 25;
inline constexpr size_t rewardSlots = 30;
inline constexpr size_t structureNameBytes = 9;
inline constexpr int mapSlots = 14;
inline constexpr int rowBias = 4;
inline constexpr int regionCount = 40;

} // namespace map_limits

namespace game_limits
{

inline constexpr size_t armySlots = 4;

} // namespace game_limits

namespace board
{

inline constexpr int directions = static_cast<int>(record_size::directions);
inline constexpr int detachmentSlots = static_cast<int>(map_limits::detachmentSlots);
inline constexpr int unitsPerCard = static_cast<int>(record_size::unitsPerCard);
inline constexpr int squadMembers = 5;
inline constexpr int leader = squadMembers - 1; // The others are its followers.

} // namespace board
