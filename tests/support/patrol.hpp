#pragma once

#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace test_support
{

// An infantry unit on a small map with open ground.
struct Patrol
{
    UnitType infantry{.flags = unit_type_flag::infantry};
    std::unique_ptr<Session> session = std::make_unique<Session>();

    Patrol()
    {
        auto & map = session->map;
        map.width = 9;
        map.height = 8;
        map.tiles.allocate(72);
        REQUIRE(map.tiles);
        session->battle = std::make_unique<Battle>();
        session->search.routeCosts.allocate(72);
        REQUIRE(session->search.routeCosts);
        session->count = 1;
        session->selected = 0;
        auto & scout = session->units.front();
        scout.unitType = &infantry;
        scout.position = {.x = 2, .y = 0};
        scout.movementPoints = 4;
    }

    [[nodiscard]] Tile & crossing() const { return session->map.tiles.at((4 * session->map.height) + map_limits::rowBias); }
};

} // namespace test_support
