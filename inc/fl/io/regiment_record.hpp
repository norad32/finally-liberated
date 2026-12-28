#pragma once

#include "fl/battle/limits.hpp"
#include "fl/io/record_size.hpp"
#include <cstddef>
#include <cstdint>

// Packed version-1090 fields shared with the regional scenario files.
// A company has two variable-length labels before its fixed record.
namespace regiment_record
{

inline constexpr size_t cursor = record_size::titleBytes + 1;
inline constexpr size_t count = cursor + 1;
inline constexpr size_t presence = count + 4;
inline constexpr size_t region = presence + 2;
inline constexpr size_t actions = region + 1;
inline constexpr size_t grid = actions + 1;
inline constexpr size_t gridBytes = map_limits::detachmentSlots * record_size::unitsPerCard * 4 * sizeof(uint32_t);
inline constexpr size_t bytes = grid + gridBytes;
inline constexpr size_t companyMask = count + 3;
inline constexpr size_t companyCommanderTail = companyMask + 2;
inline constexpr size_t companyCommanderTailBytes = map_limits::companyCommanderBytes - cursor;
inline constexpr size_t serial = companyCommanderTail + companyCommanderTailBytes;
inline constexpr size_t companyBytes = serial + 3;
inline constexpr size_t detachmentBytes = 35;
inline constexpr unsigned detachmentSlotMask = 15U;
inline constexpr int liveBits = 24;
inline constexpr unsigned liveMask = 0xffffffU;
inline constexpr unsigned firstUnitBit = 0x800000U;
[[nodiscard]] constexpr unsigned liveUnits(int unitCount) noexcept
{
    return liveMask & (liveMask << static_cast<unsigned>(liveBits - unitCount));
}
[[nodiscard]] constexpr unsigned unitBit(int index) noexcept
{
    return firstUnitBit >> static_cast<unsigned>(index);
}
inline constexpr unsigned stacked = 128U;
inline constexpr unsigned countMask = stacked - 1;
inline constexpr unsigned mobile = 16U;
inline constexpr size_t packedRegimentBytes = 4130;
inline constexpr size_t packedCompanyBytes = 66;
static_assert(bytes == packedRegimentBytes && companyBytes == packedCompanyBytes);

} // namespace regiment_record

// The live mask is big-endian; the adjacent detachment card ID is little-endian.
namespace transfer_record
{

inline constexpr size_t name = 2;
inline constexpr size_t strength = name + record_size::titleBytes;
inline constexpr size_t high = strength + 1;
inline constexpr size_t middle = high + 1;
inline constexpr size_t low = middle + 1;
inline constexpr size_t keyLow = low + 1;
inline constexpr size_t keyHigh = keyLow + 1;
inline constexpr size_t status = keyHigh + 1;
inline constexpr size_t hasMissingUnits = status + 1;
inline constexpr size_t region = hasMissingUnits + 1;
static_assert(region + 1 == regiment_record::detachmentBytes);

} // namespace transfer_record
