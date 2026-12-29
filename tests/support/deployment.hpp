#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace test_support
{

// One infantry unit on an empty map.
struct Deployment
{
    static constexpr int flankAttack = 0x3200;
    static constexpr int relief = 0x4200;
    static constexpr int tiles = 70;
    static constexpr int homeDepth = 15;
    UnitType infantry{.flags = unit_type_flag::infantry};
    DetachmentCard card{};
    std::unique_ptr<Session> session = std::make_unique<Session>();

    Deployment()
    {
        auto & map = session->map;
        map.width = tiles;
        map.height = tiles + (2 * map_limits::rowBias);
        map.tiles.allocate(static_cast<size_t>(map.width) * static_cast<size_t>(map.height));
        REQUIRE(map.tiles);
        session->count = 1;
        session->armies.front().cards.front() = &card;
        auto & unit = session->units.front();
        unit.unitType = &infantry;
        unit.position = {.x = 0, .y = -2};
    }

    [[nodiscard]] Tile & tile(int x, int y) const
    {
        return session->map.tiles.at((x * session->map.height) + y + map_limits::rowBias);
    }

    // Leave the flank areas as the only place to stand.
    void blockHomeEdge() const
    {
        for (int x = 0; x < homeDepth; x++)
        {
            for (int y = 0; y < tiles; y++)
            {
                tile(x, y).terrain = board::impassableToFoot;
            }
        }
    }
};

struct Muster : Deployment
{
    static constexpr int home = 5;
    static constexpr int flank = 60;
    UnitType heavy{.flags = unit_type_flag::infantry};

    // One light unit on the flank and one heavy unit on the home edge.
    void split(int flankCost, int homeCost)
    {
        session->deploymentAreas = deploymentAreas(flankAttack, 0);
        session->count = 2;
        infantry.cost = static_cast<int16_t>(flankCost);
        heavy.cost = static_cast<int16_t>(homeCost);
        session->units.front().position = {.x = flank, .y = 5};
        session->units.at(1).unitType = &heavy;
        session->units.at(1).position = {.x = home, .y = 5};
    }

    void enlist(int count, int cost)
    {
        infantry.cost = static_cast<int16_t>(cost);
        card.cost = static_cast<int16_t>(count * cost);
        session->count = count;

        for (Unit & unit : std::span{session->units}.first(static_cast<size_t>(count)))
        {
            unit = session->units.front();
        }
    }
};

} // namespace test_support
