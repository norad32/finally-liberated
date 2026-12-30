#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>

namespace
{

struct RouteMap : test_support::TwoUnits
{
    RouteMap()
    {
        session->search.routeCosts.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        type.flags = unit_type_flag::vehicle;
        type.halfMovementRate = 12;
        shooter->movementPoints = 24;
        timing->drive.front().front() = {.steps = {{{.ms = 10, .dy = -2}}}, .count = 1};
    }

    Tile & tile(int x, int y)
    {
        Tile * result = mapTile(session->map, x, y);
        REQUIRE(result);
        return *result;
    }

    void move(int x, int y, bool formation = false)
    {
        REQUIRE(submit(*game, battle_order::Move{.goal = {.x = x, .y = y}, .inFormation = formation}));
    }

    void finish()
    {
        StepView view;
        for (int i = 1; (i <= 1200) && !battle->activity.idle(); i++)
        {
            REQUIRE(stepBattle(*game, 10, view));
            if (i % 20 == 0)
            {
                REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
            }
        }
        REQUIRE(battle->activity.idle());
    }
};

struct Approach : RouteMap
{
    DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&foe}};

    Approach()
    {
        session->flags = session_flag::quickBattle;
        session->currentPlayer = 1;
        session->search.influence.allocate(size_t{size} * size);
        REQUIRE(session->search.influence);
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 100;
        session->armies.at(1).cards.front() = &card;
        battle->lastUnitIndex = -1;
        type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
        foe.flags = unit_type_flag::vehicle;
        foe.halfMovementRate = 4;
        foe.closeAssaultFactor = 10;
        foe.count = 1;
        foe.weaponsInSlot.front() = 1;
        foe.baseHitChance.front() = 10;
        foe.weapon.front() = &gun;
        timing->closeCombat.front().fill({.ms = {10}, .count = 1});
        target->position = {.x = 2, .y = 3};
        shooter->position = {.x = 4, .y = 2};
        target->shotsRemaining = 1;
        target->movementPoints = 4;
    }
};

} // namespace

TEST_CASE_METHOD(Approach, "GiveAiOrder_Should_IgnoreTargetAlongWholeRoute_If_VehicleCharges", "[battle][route_search]")
{
    const int points = GENERATE(3, 4, 5);
    CAPTURE(points);
    target->movementPoints = points;
    REQUIRE(giveAiOrder(*game) == BattleActivityResult::Stop);
    CHECK(target->route.charging == (points >= 4));
}

TEST_CASE_METHOD(Approach, "GiveAiOrder_Should_LeaveTargetInPlace_If_ChargeWasPlanned", "[battle][route_search]")
{
    REQUIRE(giveAiOrder(*game) == BattleActivityResult::Stop);
    REQUIRE(target->route.charging);
    REQUIRE(session->selected == 1);
    CHECK_FALSE(withinMovement(*session, 4, 2));
}

TEST_CASE_METHOD(RouteMap, "Move_Should_StopShortOfASealedFormationDestination", "[battle][route_search]")
{
    const int blocked = GENERATE(1, 2, 3);
    CAPTURE(blocked);
    Unit & mate = add(type, 0, {.x = 16, .y = 10});
    mate.movementPoints = 8;
    for (int i = 0; i < blocked; i++)
    {
        tile(16, 6 + i).sealed = true;
    }
    move(10, 6, true);
    finish();
    CHECK(mate.position.x == 16);
    CHECK(mate.position.y == 6 + blocked);
}

TEST_CASE_METHOD(RouteMap, "Move_Should_KeepFormationUpToTheNorthernEdge", "[battle][route_search]")
{
    const int row = GENERATE(-3, -2, -1, 0);
    CAPTURE(row);
    Unit & mate = add(type, 0, {.x = 16, .y = row});
    mate.movementPoints = 8;
    move(10, 6, true);
    finish();
    CHECK(mate.position.y == -4);
}

TEST_CASE_METHOD(RouteMap, "Move_Should_TryTheLeadUnitsDestination_If_TheFormationCannotAdvance", "[battle][route_search]")
{
    Unit & mate = add(type, 0, {.x = 16, .y = 10});
    mate.movementPoints = 8;
    tile(16, 9).sealed = true;
    move(10, 9, true);
    CHECK(mate.route.goal.x == 12);
    CHECK(mate.route.goal.y == 9);
}

TEST_CASE_METHOD(RouteMap, "Move_Should_LeaveASurroundedMateBehind", "[battle][route_search]")
{
    Unit & mate = add(type, 0, {.x = 16, .y = 10});
    mate.movementPoints = 8;
    mate.route.goal = mate.position;
    for (int direction = 0; direction < board::directions; direction++)
    {
        const Position neighbour = board::adjacent(mate.position, direction);
        tile(neighbour.x, neighbour.y).sealed = true;
    }
    move(10, 9, true);
    finish();
    REQUIRE(shooter->position.y == 9);
    CHECK(mate.movementPoints == 8);
    CHECK(sameTile(mate.position, mate.route.goal));
}

TEST_CASE_METHOD(RouteMap, "Move_Should_LeaveNoUndoForASealedDestination", "[battle][route_search]")
{
    tile(10, 9).sealed = true;
    move(10, 9);
    finish();
    CHECK_FALSE(submit(*game, battle_order::Undo{}));
    CHECK(shooter->movementPoints == 24);
}

TEST_CASE_METHOD(RouteMap, "Move_Should_StartOnlyRoutesWithinTheMovementCostLimit", "[battle][route_search]")
{
    const int distance = GENERATE(63, 72);
    const bool road = GENERATE(false, true);
    CAPTURE(distance, road);
    constexpr size_t tiles = size_t{size} * 88;
    session->map.height = 88;
    session->map.tiles.allocate(tiles);
    session->search.routeCosts.allocate(tiles);
    REQUIRE(session->map.tiles);
    REQUIRE(session->search.routeCosts);
    std::ranges::fill(session->map.tiles.view(), Tile{.sealed = true});
    for (int row = 0; row <= distance; row++)
    {
        tile(10, row) = {.terrain = board::difficultTerrain};
    }
    tile(10, 0).terrain = road ? board::roadTerrain : board::openTerrain;
    tile(10, 1).terrain = board::openTerrain;
    target->position.x = 18;
    shooter->position.y = distance;
    session->zoom = 2;
    move(10, 0);
    CHECK(shooter->movementPoints == ((distance == 63 && road) ? 20 : 24));
}

TEST_CASE_METHOD(RouteMap, "Charge_Should_EndWithoutMoving_If_NoApproachIsOpen", "[battle][route_search]")
{
    const int distance = GENERATE(2, 3, 4);
    CAPTURE(distance);
    target->position.y = shooter->position.y + distance;
    for (int direction = 0; direction < board::directions; direction++)
    {
        const Position neighbour = board::adjacent(shooter->position, direction);
        tile(neighbour.x, neighbour.y).sealed = true;
    }
    REQUIRE(submit(*game, battle_order::Charge{.target = 1}));
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    CHECK(battle->activity.idle());
    CHECK(shooter->movementPoints == 24);
}

TEST_CASE_METHOD(RouteMap, "Move_Should_FinishAZigzagBeyondEightChangesOfDirection", "[battle][route_search]")
{
    const int length = GENERATE(7, 8, 9, 10);
    CAPTURE(length);
    shooter->position = {.x = 0, .y = 10, .facing = board::standing(1)};
    timing->drive.front().at(1) = {.steps = {{{.ms = 10, .dx = 2, .dy = -1}}}, .count = 1};
    timing->drive.front().at(3) = {.steps = {{{.ms = 10, .dx = 2, .dy = 1}}}, .count = 1};
    for (int x = 0; x <= length; x++)
    {
        tile(x, 10).crossings = x % 2 == 0 ? 0x82 : 0x28;
    }
    move(length, 10);
    finish();
    CHECK(shooter->position.x == length);
    CHECK(shooter->position.y == 10);
    CHECK(shooter->movementPoints == 24 - (2 * length));
}
