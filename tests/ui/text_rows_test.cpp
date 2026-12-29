#include "fl/ui/text_rows.hpp"
#include "support/typeface.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace
{

struct WrappedText : test_support::Typeface
{
    [[nodiscard]] std::vector<std::string> rows(std::string_view text, int width)
    {
        std::vector<std::string> result;
        REQUIRE(forEachTextRow(file(), text, width, [&result](const char * row) { result.emplace_back(row); }));
        return result;
    }
};

using Rows = std::vector<std::string>;

} // namespace

TEST_CASE_METHOD(WrappedText, "ForEachTextRow_Should_KeepOneRow_If_TextFitsExactly", "[ui][text]")
{
    CHECK(rows("ab cd", 50) == Rows{"ab cd"});
}

TEST_CASE_METHOD(WrappedText, "ForEachTextRow_Should_KeepSpaceWithRow_If_NextWordOverflows", "[ui][text]")
{
    CHECK(rows("ab cd", 40) == Rows{"ab ", "cd"});
}

TEST_CASE_METHOD(WrappedText, "ForEachTextRow_Should_DropSpace_If_SpaceOverflows", "[ui][text]")
{
    CHECK(rows("ab cd", 20) == Rows{"ab", "cd"});
}

TEST_CASE_METHOD(WrappedText, "ForEachTextRow_Should_BreakLongWord", "[ui][text]")
{
    CHECK(rows("abcde", 30) == Rows{"abc", "de"});
}

TEST_CASE_METHOD(WrappedText, "ForEachTextRow_Should_KeepBlankRows", "[ui][text]")
{
    CHECK(rows("a\n\nb\n", 50) == Rows{"a", "", "b", ""});
}

TEST_CASE_METHOD(WrappedText, "ForEachTextRow_Should_ReturnOneBlankRow_If_TextIsEmpty", "[ui][text]")
{
    CHECK(rows("", 50) == Rows{""});
}

TEST_CASE_METHOD(WrappedText, "ForEachTextRow_Should_Fail_If_CharacterIsWiderThanRow", "[ui][text]")
{
    CHECK_FALSE(forEachTextRow(file(), "a", 5, [](const char *) {}));
}
