#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

int compareText(const char * left, const char * right);

namespace text
{

// Legacy fields can occupy the full width without a terminating zero.
// Keep the original bytes and provide a terminator outside the field.
template <size_t Width>
[[nodiscard]] std::array<char, Width + 1> field(std::span<const uint8_t> bytes)
{
    std::array<char, Width + 1> result{};

    if (bytes.size() >= Width)
    {
        memcpy(result.data(), bytes.data(), Width);
    }

    return result;
}

// Game strings and fixed save fields use byte counts, including for %.Ns
// precision. Keep the truncated prefix, but never display a failed conversion.
template <class... Args>
void write(std::span<char> destination, const char * format, Args... args)
{
    if (destination.empty())
    {
        return;
    }

    if (snprintf(destination.data(), destination.size(), format, args...) < 0)
    {
        destination.front() = '\0';
    }
}

} // namespace text
