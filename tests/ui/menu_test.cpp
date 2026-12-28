#include "fl/game.hpp"
#include "fl/surface.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <new>

namespace
{

// Eleven values over 100 pixels of travel. The handle for value five covers pixels 66 to 81.
struct Slider
{
    static constexpr Rect bar{.x = 0, .y = 0, .w = scroll_bar::fixedHeight + 100, .h = scroll_bar::side};
    static constexpr int page = 3;
    static inline int value;
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    Slider() { REQUIRE(game); }

    [[nodiscard]] int press(int x) const
    {
        value = 5;
        game->x = x;
        scroll_bar::press(*game, bar, value, 11, page, [](Game & /*game*/, int next) { value = next; });
        return value;
    }
};

} // namespace

TEST_CASE_METHOD(Slider, "Press_Should_CentreHandleOnPointer_If_HandleIsPressed", "[ui][menu]")
{
    CHECK(press(80) == 6);
}

TEST_CASE_METHOD(Slider, "Press_Should_MoveOnePage_If_TrackIsPressed", "[ui][menu]")
{
    CHECK(press(100) == 5 + page);
}

TEST_CASE_METHOD(Slider, "Press_Should_MoveOneStep_If_ArrowIsPressed", "[ui][menu]")
{
    CHECK(press(2) == 4);
}
