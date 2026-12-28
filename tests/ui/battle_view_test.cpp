#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/surface.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <new>

namespace
{

struct Briefing
{
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    Briefing()
    {
        REQUIRE(game);
        game->screen = Screen::Briefing;
        auto & button = game->answers.front().art;
        button.width = 1;
        button.height = 1;
        button.frames = 3;
        REQUIRE(button.allocate(3));
        button.view().subspan(1).front() = 0x1234;
        button.view().back() = 0x5678;
    }
};

struct Battlefield
{
    static constexpr auto whitePixel = 0xffdf;
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    Battlefield()
    {
        REQUIRE(game);
        auto & session = game->session;
        session.battle = std::make_unique<Battle>();
        session.zoom = board::fullZoom;
        session.view.colour.allocate(viewport::paddedArea);
        session.view.depth.allocate(viewport::paddedArea);
        REQUIRE(session.view.colour);
        REQUIRE(session.view.depth);
        session.map.width = 64;
        session.map.height = 64;
        session.map.tiles.allocate(4096);
        REQUIRE(session.map.tiles);
        session.map.sets.front().colours.allocate(1);
        REQUIRE(session.map.sets.front().colours);
        session.count = 2;
        auto & unit = session.units.front();
        unit.flags = 1;
        unit.position = {.x = 24, .y = 24};
        unit.target = 1;
        session.units.at(1).position = {.x = 32, .y = 28};
    }
};

} // namespace

TEST_CASE_METHOD(Briefing, "DrawSession_Should_ShowPressedFrame_If_ButtonIsHeld", "[ui][feedback]")
{
    handoverAndDeploymentInput(game.get(), {.type = EventType::Down, .x = 339, .y = 279});
    drawSession(game.get());
    CHECK(game->surface.pixels.at(240).at(300) == 0x5678);
}

TEST_CASE_METHOD(Briefing, "DrawSession_Should_RestoreIdleFrame_If_ReleasedOutside", "[ui][feedback]")
{
    handoverAndDeploymentInput(game.get(), {.type = EventType::Down, .x = 301, .y = 241});
    handoverAndDeploymentInput(game.get(), {.type = EventType::Up, .x = 301, .y = 280});
    drawSession(game.get());
    CHECK(game->surface.pixels.at(240).at(300) == 0x1234);
}

TEST_CASE_METHOD(Battlefield, "FollowUnit_Should_MoveCornerMapFrameImmediately", "[ui][feedback]")
{
    followUnit(game.get(), &game->session.units.front(), false);
    CHECK(game->surface.pixels.at(44).at(522) == whitePixel);
}

TEST_CASE_METHOD(Battlefield, "FollowUnit_Should_FrameBothEndpoints_If_TargetIsNearby", "[ui][feedback]")
{
    followUnit(game.get(), &game->session.units.front(), true);
    CHECK(game->surface.pixels.at(48).at(530) == whitePixel);
}

TEST_CASE_METHOD(Battlefield, "FollowUnit_Should_LeaveViewAlone_If_UnitIsHidden", "[ui][feedback]")
{
    game->session.units.front().flags = 0;
    followUnit(game.get(), &game->session.units.front(), false);
    CHECK(game->surface.pixels.at(44).at(522) == 0);
}
