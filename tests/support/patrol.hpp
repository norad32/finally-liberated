#pragma once

#include "battle/movement/route_search.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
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

// A vehicle needs free ground beside its path. The other unit stands diagonally ahead.
struct CloseCombat : Patrol
{
    static constexpr uint32_t vehicle = 0x50U;
    UnitType tank{.flags = vehicle};

    CloseCombat()
    {
        session->count = 2;
        auto & attacker = session->units.front();
        attacker.unitType = &tank;
        attacker.position = {.x = 2, .y = 3};
        attacker.movementPoints = 16;
        attacker.route.goal = attacker.position;
        auto & defender = session->units.at(1);
        defender.unitType = &tank;
        defender.armyIndex = 1;
        defender.position = {.x = 4, .y = 2};
        defender.route.goal = defender.position;
    }

    [[nodiscard]] int approach() { return routeCost(*session, session->units.front(), 4, 2, true); }
};

} // namespace test_support
