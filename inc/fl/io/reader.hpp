#pragma once

#include "fl/io/asset.hpp"
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

struct Reader
{
    const uint8_t * p;
    size_t left;
    bool failed;

    [[nodiscard]] std::span<const uint8_t> remaining() const noexcept { return {p, left}; }

    struct ShortRead
    {
        size_t requested;
        size_t remaining;
    };

    [[nodiscard]] std::expected<std::span<const uint8_t>, ShortRead> read(size_t count) noexcept
    {
        if (failed || (count > left))
        {
            failed = true;
            return std::unexpected(ShortRead{.requested = count, .remaining = left});
        }

        const std::span input{p, left};
        const auto remaining = input.subspan(count);
        p = remaining.data();
        left = remaining.size();
        return input.first(count);
    }
};

[[nodiscard]] inline Reader readerOf(std::span<const uint8_t> bytes) noexcept
{
    return {.p = bytes.data(), .left = bytes.size(), .failed = false};
}

const uint8_t * take(Reader * reader, size_t count);
uint8_t byte(Reader * reader);
uint16_t word(Reader * reader);
uint32_t dword(Reader * reader);

namespace binary
{

inline constexpr unsigned byteBits = 8;
inline constexpr unsigned wordBits = 16;
inline constexpr unsigned highByteShift = 24;

[[nodiscard]] constexpr unsigned bit(unsigned index) noexcept
{
    return 1U << index;
}
[[nodiscard]] constexpr unsigned bit(int index) noexcept
{
    return bit(static_cast<unsigned>(index));
}

// The legacy arithmetic right shift rounds negative screen coordinates
// down, unlike C++ signed division. The complement form avoids -INT_MIN.
[[nodiscard]] constexpr int floorShift(int value, unsigned bits) noexcept
{
    if (value >= 0)
    {
        return static_cast<int>(static_cast<unsigned>(value) >> bits);
    }

    return -1 - static_cast<int>(static_cast<unsigned>(-1 - value) >> bits);
}
static_assert(floorShift(-3, 1) == -2 && floorShift(3, 1) == 1);

[[nodiscard]] constexpr int toggleLowBit(int value) noexcept
{
    return static_cast<int>(static_cast<unsigned>(value) ^ 1U);
}
// Preserve the promoted signed result for coordinate arithmetic. Only
// the mask operation is unsigned, including on negative map positions.
[[nodiscard]] constexpr int masked(int value, unsigned mask) noexcept
{
    return static_cast<int>(static_cast<unsigned>(value) & mask);
}
[[nodiscard]] constexpr int parity(int value) noexcept
{
    return masked(value, 1U);
}

// A byte-sized stat is signed in the game, including negative modifiers
// and the all-ones sentinel. Promote the low byte without losing its sign.
[[nodiscard]] constexpr int signExtend(uint8_t value) noexcept
{
    constexpr int byteRange = UINT8_MAX + 1;
    return value <= INT8_MAX ? static_cast<int>(value) : value - byteRange;
}

// Signed fields use the same little-endian bit patterns as unsigned
// fields, including the all-ones sentinel. Keep short reads sticky.
inline int8_t signedByte(Reader * reader)
{
    return std::bit_cast<int8_t>(byte(reader));
}
inline int16_t signedWord(Reader * reader)
{
    return std::bit_cast<int16_t>(word(reader));
}
inline int32_t signedDword(Reader * reader)
{
    return std::bit_cast<int32_t>(dword(reader));
}

} // namespace binary

Reader resource(File file, const char * key);
Reader archiveMember(File archive, const char * key);
bool message(Reader table, int id, char * out, size_t capacity);
