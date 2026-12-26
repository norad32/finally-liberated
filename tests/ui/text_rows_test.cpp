#include "fl/io/asset.hpp"
#include "fl/ui/text_rows.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace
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

    [[nodiscard]] std::vector<std::string> rows(std::string_view text, int width)
    {
        std::vector<std::string> result;
        const File font{.bytes = data.data(), .size = data.size()};
        REQUIRE(forEachTextRow(font, text, width, [&result](const char * row) { result.emplace_back(row); }));
        return result;
    }
};

using Rows = std::vector<std::string>;

} // namespace

TEST_CASE_METHOD(Typeface, "ForEachTextRow_Should_KeepOneRow_If_TextFitsExactly", "[ui][text]")
{
    CHECK(rows("ab cd", 50) == Rows{"ab cd"});
}

TEST_CASE_METHOD(Typeface, "ForEachTextRow_Should_KeepSpaceWithRow_If_NextWordOverflows", "[ui][text]")
{
    CHECK(rows("ab cd", 40) == Rows{"ab ", "cd"});
}

TEST_CASE_METHOD(Typeface, "ForEachTextRow_Should_DropSpace_If_SpaceOverflows", "[ui][text]")
{
    CHECK(rows("ab cd", 20) == Rows{"ab", "cd"});
}

TEST_CASE_METHOD(Typeface, "ForEachTextRow_Should_BreakLongWord", "[ui][text]")
{
    CHECK(rows("abcde", 30) == Rows{"abc", "de"});
}

TEST_CASE_METHOD(Typeface, "ForEachTextRow_Should_KeepBlankRows", "[ui][text]")
{
    CHECK(rows("a\n\nb\n", 50) == Rows{"a", "", "b", ""});
}

TEST_CASE_METHOD(Typeface, "ForEachTextRow_Should_ReturnOneBlankRow_If_TextIsEmpty", "[ui][text]")
{
    CHECK(rows("", 50) == Rows{""});
}

TEST_CASE_METHOD(Typeface, "ForEachTextRow_Should_Fail_If_CharacterIsWiderThanRow", "[ui][text]")
{
    const File font{.bytes = data.data(), .size = data.size()};
    CHECK_FALSE(forEachTextRow(font, "a", 5, [](const char *) {}));
}
