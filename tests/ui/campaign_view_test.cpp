#include "fl/campaign/strategic_map.hpp"
#include "fl/game.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <new>

namespace
{

struct MapView
{
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    MapView()
    {
        REQUIRE(game);
        game->screen = Screen::StrategicMap;
        game->session.strategicMap.reset(new (std::nothrow) StrategicMap{});
        REQUIRE(game->session.strategicMap);
        auto & map = *game->session.strategicMap;
        map.clear_hint = true;
        map.width = 1226;
        map.height = 714;
        map.work.allocate(size_t{1226} * 714);
        REQUIRE(map.work);
    }
};

} // namespace

TEST_CASE_METHOD(MapView, "DrawStrategicMap_Should_ShowPannedOriginAtTopOfViewport", "[ui][feedback]")
{
    auto & map = *game->session.strategicMap;
    map.x = -12;
    map.y = -1;
    map.work.at(1226 + 12) = 0x4321;
    drawStrategicMap(game.get());
    CHECK(game->surface.pixels.at(83).front() == 0x4321);
}

TEST_CASE_METHOD(MapView, "DrawStrategicMap_Should_UseDisabledFrame_If_NoPreviousRegiment", "[ui][feedback]")
{
    auto & previous = game->session.strategicMap->controls.front();
    previous.command = 100;
    previous.art.width = 1;
    previous.art.height = 1;
    previous.art.frames = 4;
    REQUIRE(previous.art.allocate(4));
    previous.art.view().back() = 0x7c00;
    drawStrategicMap(game.get());
    CHECK(game->surface.pixels.front().front() == 0x7c00);
}
