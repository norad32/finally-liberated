#pragma once

#include "fl/io/asset.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace test_support
{

// Every printable character shares one blank glyph that advances ten pixels.
struct Typeface
{
    static constexpr size_t first = 32;
    static constexpr size_t last = 126;
    static constexpr size_t offsets = 4;
    static constexpr size_t glyphBytes = 2;
    static constexpr size_t tableBytes = (last - first + 1) * sizeof(uint16_t);
    std::array<uint8_t, offsets + tableBytes + glyphBytes> data{first, last, 0, 13};

    Typeface()
    {
        for (size_t i = 0; i < tableBytes; i += sizeof(uint16_t))
        {
            data.at(offsets + i) = tableBytes;
        }

        data.at(offsets + tableBytes) = (9U << 3U) | 1U;
        data.back() = 15;
    }

    [[nodiscard]] File file() { return {.bytes = data.data(), .size = data.size()}; }
};

} // namespace test_support
