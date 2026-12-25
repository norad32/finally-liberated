#include "fl/core/input.hpp"
#include "fl/media/movie.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("MovieSkip_Should_SkipPlayback_If_SpaceIsPressed", "[media][movie]")
{
    CHECK(movieSkip({.type = EventType::Key, .key = ' '}));
}

TEST_CASE("MovieSkip_Should_ContinuePlayback_If_MouseButtonIsReleased", "[media][movie]")
{
    CHECK_FALSE(movieSkip({.type = EventType::Up}));
}

TEST_CASE("MovieSkip_Should_ContinuePlayback_If_EnterIsPressed", "[media][movie]")
{
    CHECK_FALSE(movieSkip({.type = EventType::Key, .key = '\r'}));
}
