#pragma once

#include "fl/io/asset.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

// Count the characters of the first row. A row ends at a newline or after the last word that
// fits. The space after that word belongs to the row unless it is the character that overflows.
[[nodiscard]] size_t textRowLength(File font, std::string_view text, int width);

// Drop the line break or spaces after a row. Returns false after the last row.
bool skipRowBreak(std::string_view & remaining);

// Pass each row to the callback. Fails if a row is too long to store.
bool forEachTextRow(File font, std::string_view text, int width, const auto & callback)
{
    constexpr size_t rowBytes = 128;

    for (bool more = true; more; more = skipRowBreak(text))
    {
        std::array<char, rowBytes> row{};
        const size_t length = textRowLength(font, text, width);
        const bool blank = text.empty() || text.starts_with('\n');

        if ((length >= row.size()) || ((length == 0) && !blank))
        {
            return false;
        }

        std::ranges::copy(text.substr(0, length), row.begin());
        callback(row.data());
        text.remove_prefix(length);
    }

    return true;
}
