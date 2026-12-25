#pragma once

#include <cstddef>

namespace record_size
{

inline constexpr size_t companyLeaderBytes = 73;
inline constexpr size_t detachmentLeaderBytes = 28;
inline constexpr size_t armourRowBytes = 11;
inline constexpr size_t damageEntries = 12;
inline constexpr size_t directions = 8;
inline constexpr size_t mapLabelBytes = 26;
inline constexpr size_t mapPathBytes = 60;
inline constexpr size_t unitsPerCard = 16;
inline constexpr size_t rosterNameBytes = 25;
inline constexpr size_t temporaryNameBytes = 20;
inline constexpr size_t titleBytes = 24;
inline constexpr size_t unitNameBytes = 21;
inline constexpr size_t weaponNameBytes = 27;
inline constexpr size_t weaponSlots = 6;

} // namespace record_size
