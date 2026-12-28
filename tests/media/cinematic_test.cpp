#include "fl/core/input.hpp"
#include "fl/media/cinematic.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("CinematicSkip_Should_SkipPlayback_If_SpaceIsPressed", "[media][cinematic]")
{
    CHECK(cinematicSkip({.type = EventType::Key, .key = ' '}));
}

TEST_CASE("CinematicSkip_Should_ContinuePlayback_If_MouseButtonIsReleased", "[media][cinematic]")
{
    CHECK_FALSE(cinematicSkip({.type = EventType::Up}));
}

TEST_CASE("CinematicSkip_Should_ContinuePlayback_If_EnterIsPressed", "[media][cinematic]")
{
    CHECK_FALSE(cinematicSkip({.type = EventType::Key, .key = '\r'}));
}
