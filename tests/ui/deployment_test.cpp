#include "fl/ui/button.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>

namespace
{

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

TEST_CASE_METHOD(OverlappingButtons, "ButtonAt_Should_SelectTopButton_If_BothPixelsAreOpaque", "[ui][deployment]")
{
    CHECK(buttonAt(buttons.data(), 2, 20, 10) == 20);
}

TEST_CASE_METHOD(OverlappingButtons, "ButtonAt_Should_SelectLowerButton_If_TopPixelIsTransparent", "[ui][deployment]")
{
    CHECK(buttonAt(buttons.data(), 2, 21, 10) == 10);
}

TEST_CASE_METHOD(OverlappingButtons, "ButtonAt_Should_ReturnNoCommand_If_PointerIsPastRightEdge", "[ui][deployment]")
{
    CHECK(buttonAt(buttons.data(), 2, 22, 10) == 0);
}
