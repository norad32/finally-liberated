#include "fl/ui/text_rows.hpp"
#include "fl/io/asset.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

size_t textRowLength(File font, std::string_view text, int width)
{
    int used = 0;
    size_t word = 0;

    for (size_t i = 0; (i < text.size()) && (text.at(i) != '\n'); i++)
    {
        const std::array<char, 2> glyph{text.at(i), 0};
        used += textWidth(font, glyph.data());

        if (used > width)
        {
            return (text.at(i) == ' ') || (word == 0) ? i : word;
        }

        if (text.at(i) == ' ')
        {
            word = i + 1;
        }
    }

    return std::min(text.size(), text.find('\n'));
}

bool skipRowBreak(std::string_view & remaining)
{
    if (remaining.empty())
    {
        return false;
    }

    const bool newline = remaining.starts_with('\n');
    remaining.remove_prefix(static_cast<size_t>(newline));

    while (remaining.starts_with(' '))
    {
        remaining.remove_prefix(1);
    }

    // A trailing newline still leaves one empty row.
    return newline || !remaining.empty();
}
