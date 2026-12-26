#include "fl/battle.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <new>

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

namespace
{

// A vehicle needs free ground beside its path. The other unit stands diagonally ahead.
struct Assault : Patrol
{
    static constexpr uint32_t vehicle = 0x50U;
    UnitType tank{.flags = vehicle};

    Assault()
    {
        session->count = 2;
        auto & attacker = session->units.front();
        attacker.unitType = &tank;
        attacker.position = {.x = 2, .y = 3};
        attacker.movement = 16;
        attacker.route.goal = attacker.position;
        auto & defender = session->units.at(1);
        defender.unitType = &tank;
        defender.side = 1;
        defender.position = {.x = 4, .y = 2};
        defender.route.goal = defender.position;
    }

    [[nodiscard]] int approach() { return routeCost(session.get(), &session->units.front(), 4, 2, true); }
};

} // namespace

TEST_CASE_METHOD(Assault, "RouteCost_Should_IgnoreTargetAlongWholePath_If_VehicleCharges", "[battle][routes]")
{
    const int charge = approach();
    session->count = 1;
    CHECK(charge == approach());
}

TEST_CASE_METHOD(Assault, "RouteCost_Should_LeaveTargetInPlace_If_ChargeWasPlanned", "[battle][routes]")
{
    REQUIRE(approach() > 0);
    CHECK(routeBlocker(session.get(), &session->units.front(), 4, 2) == &session->units.at(1));
}

TEST_CASE_METHOD(Assault, "RouteBlocker_Should_IgnoreUnitWithoutTile", "[battle][routes]")
{
    session->units.at(1).unplaced = true;
    CHECK(routeBlocker(session.get(), &session->units.front(), 4, 2) == nullptr);
}

TEST_CASE_METHOD(Assault, "ChargeTarget_Should_KeepLastPath", "[battle][routes]")
{
    const std::unique_ptr<Game> game{new (std::nothrow) Game{}};
    REQUIRE(game);
    game->session.battle = std::make_unique<Battle>();
    game->session.turn = 1;
    auto & attacker = game->session.units.front();
    attacker = session->units.front();
    game->session.units.at(1) = session->units.at(1);
    attacker.route.runs.front() = Run{.length = 2, .direction = 1};
    chargeTarget(game.get(), &attacker, &game->session.units.at(1));
    CHECK(attacker.route.runs.front().length == 2);
}

TEST_CASE("RingCell_Should_ListAllTilesWithinTwoSteps", "[battle][routes]")
{
    const Position center{.x = GENERATE(6, 7), .y = 6};

    for (int i = 0; i < 24; i++)
    {
        const auto tile = ringCell(center, center.x % 2, i);
        CHECK(staggeredDistance(center.x, center.y, tile.x, tile.y) == (i < 8 ? 1 : 2));
    }
}
