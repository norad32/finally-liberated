#include "fl/io/reader.hpp"
#include "fl/ui/button.hpp"
#include "support/private_directory.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>

namespace
{

struct Dialog : test_support::PrivateDirectory
{
    // One 1x1 button at (10, 20). The Ork art is transparent at that point.
    std::array<uint8_t, 53> record{};
    Button button;
    Reader reader{.p = record.data(), .left = record.size()};

    Dialog()
    {
        using std::literals::string_view_literals::operator""sv;
        record.front() = 7;
        record.at(4) = 41;
        record.at(8) = 10;
        record.at(12) = 20;
        record.at(16) = 1;
        record.at(20) = 1;
        constexpr auto name = "bin\\tac_a.img"sv;
        record.at(38) = name.size();
        std::ranges::copy(name, std::span{record}.subspan(40).begin());
        REQUIRE(std::filesystem::create_directory(root / "bin"));
        write("bin/tac_a.img", "\x64\0\0\0\1\0\0\0\1\0\0\0\0\0\0\0\0\0"sv);
        write("bin/tco_a.img", "\x64\0\0\0\1\0\0\0\1\0\0\0\0\x80\0\0\0\0"sv);
    }
};

struct OverlappingButtons
{
    std::array<Button, 2> buttons{};

    OverlappingButtons()
    {
        for (auto & button : buttons)
        {
            button.rect = {.x = 20, .y = 10, .w = 2, .h = 1};
            button.art.width = 2;
            button.art.height = 1;
            button.art.frames = 1;
            REQUIRE(button.art.allocate(2));
            button.art.view().front() = 0;
            button.art.view().back() = 0;
        }

        buttons.front().command = 10;
        buttons.back().command = 20;
        buttons.back().art.view().back() = 0x0020;
    }
};

} // namespace

TEST_CASE_METHOD(Dialog, "ReadButton_Should_UseNamedArtwork", "[ui][button]")
{
    REQUIRE(readButton(&button, root.c_str(), &reader));
    CHECK(buttonAt(&button, 1, 10, 20) == 41);
}

TEST_CASE_METHOD(Dialog, "ReadTacticalButton_Should_UseOrkArtwork_If_ArmyTypeIsOrk", "[ui][button]")
{
    REQUIRE(readTacticalButton(&button, root.c_str(), &reader, true));
    CHECK(buttonAt(&button, 1, 10, 20) == 0);
}

TEST_CASE_METHOD(Dialog, "ReadButton_Should_RejectTruncatedFilename", "[ui][button]")
{
    reader.left--;
    CHECK_FALSE(readButton(&button, root.c_str(), &reader));
}

TEST_CASE_METHOD(OverlappingButtons, "ButtonAt_Should_SelectTopButton_If_BothPixelsAreOpaque", "[ui][button]")
{
    CHECK(buttonAt(buttons.data(), 2, 20, 10) == 20);
}

TEST_CASE_METHOD(OverlappingButtons, "ButtonAt_Should_SelectLowerButton_If_TopPixelIsTransparent", "[ui][button]")
{
    CHECK(buttonAt(buttons.data(), 2, 21, 10) == 10);
}

TEST_CASE_METHOD(OverlappingButtons, "ButtonAt_Should_ReturnNoCommand_If_PointerIsPastRightEdge", "[ui][button]")
{
    CHECK(buttonAt(buttons.data(), 2, 22, 10) == 0);
}
