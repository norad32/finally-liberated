#include "fl/battle.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

struct Patrol
{
    UnitType infantry{.flags = unit_type_flag::infantry};
    std::unique_ptr<Session> session = std::make_unique<Session>();

    Patrol()
    {
        auto & map = session->map;
        map.width = 9;
        map.height = 8;
        map.cells.allocate(72);
        REQUIRE(map.cells);
        session->battle = std::make_unique<Battle>();
        session->battle->scores.allocate(72);
        REQUIRE(session->battle->scores);
        session->count = 1;
        session->selected = 0;
        auto & scout = session->units.front();
        scout.unitType = &infantry;
        scout.position = {.x = 2, .y = 0};
        scout.movement = 4;
    }

    [[nodiscard]] Cell & crossing() const { return session->map.cells.at((4 * session->map.height) + map_limits::rowBias); }
};

} // namespace

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_AllowDestination_If_LastStepSpendsRemainingPoints", "[battle][routes]")
{
    CHECK(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_RejectDirectRoute_If_OnePointShort", "[battle][routes]")
{
    session->units.front().movement = 3;
    CHECK_FALSE(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_UseRoadCost_If_RoadCrossesImpassableTerrain", "[battle][routes]")
{
    session->units.front().movement = 3;
    crossing() = Cell{.terrain = 4, .road = true};
    CHECK(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeImpassableTerrain_If_NoRoadCrossesIt", "[battle][routes]")
{
    crossing().terrain = 4;
    CHECK_FALSE(withinMovement(session.get(), 4, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeDestination_If_SealedCrossingForcesLongerRoute", "[battle][routes]")
{
    crossing().sealed = true;
    CHECK_FALSE(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_FindDetour_If_DirectCrossingIsSealed", "[battle][routes]")
{
    crossing().sealed = true;
    session->units.front().movement = 6;
    CHECK(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeOccupiedDestination", "[battle][routes]")
{
    session->count = 2;
    auto & ally = session->units.at(1);
    ally.unitType = &infantry;
    ally.position = {.x = 4, .y = 0};
    CHECK_FALSE(withinMovement(session.get(), 4, 0));
}

TEST_CASE_METHOD(Patrol, "CanLand_Should_RejectCrossing_If_DestinationDoesNotAllowEntryFromWest", "[battle][routes]")
{
    crossing().crossings = 1U << 2U;
    CHECK_FALSE(canLand(session.get(), &session->units.front(), 4, 0, 2));
}
