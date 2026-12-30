#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <expected>
#include <memory>

namespace
{

using battle_order::CallAirStrike;
using battle_order::RecallAirStrike;

struct AirSupport
{
    std::unique_ptr<Battlefield> field = std::make_unique<Battlefield>();
    BattleGame game{.battlefield = *field};
    UnitType tank{.flags = unit_type_flag::vehicle};
    UnitType bomber{.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};
    Unit * craft = &field->units.at(1);

    AirSupport()
    {
        field->scenario = 0x1300;
        field->battle = std::make_unique<Battle>();
        field->map.width = 70;
        field->map.height = 78;
        field->map.tiles.allocate(size_t{70} * 78);
        REQUIRE(field->map.tiles);
        field->count = 2;
        field->units.front().unitType = &tank;
        field->units.front().position = {.x = 30, .y = 30};
        craft->unitType = &bomber;
        craft->position = {.x = 0, .y = -2};
        craft->flags = unit_flag::flyer | unit_flag::strikeCraft | unit_flag::destroyed;
        craft->shotsRemaining = 1;
        craft->detachment = 1;
    }

    void block(int x, int y) const
    {
        Tile * tile = mapTile(field->map, x, y);
        REQUIRE(tile);
        tile->feature = 0xf0;
    }
};

} // namespace

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_EnterAlongTheDeploymentEdge", "[battle][air_support]")
{
    struct Entry
    {
        int scenario;
        int x;
        int y;
    };
    const auto entry = GENERATE(Entry{0x1100, 68, 10}, Entry{0x1200, 1, 10}, Entry{0x1300, 10, 1});
    CAPTURE(entry.scenario);
    field->scenario = entry.scenario;
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(craft->position.x == entry.x);
    CHECK(craft->position.y == entry.y);
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_LaunchTheStrikeCraftAtCruiseAltitude", "[battle][air_support]")
{
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(craft->isActive());
    CHECK(craft->altitude == 256);
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_TryAnotherColumn_If_TheFirstIsBeyondTheMap", "[battle][air_support]")
{
    const int width = GENERATE(48, 49);
    CAPTURE(width);
    field->map.width = width;
    game.random.counter = 1;
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(craft->position.x == (width == 48 ? 18 : 48));
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_SelectTheStrikeCraft", "[battle][air_support]")
{
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(field->selected == 1);
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_FaceTheTwoArmiesInOppositeDirections", "[battle][air_support]")
{
    const int player = GENERATE(0, 1);
    CAPTURE(player);
    field->armies.at(1).human = true;
    field->currentPlayer = field->viewer = craft->armyIndex = player;
    field->scenario = 0x1100;
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(board::facing(craft->position.facing) == (player == 0 ? 2 : 6));
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_MoveInlandAfterTheNorthernApproachIsBlocked", "[battle][air_support]")
{
    for (int x = 10; x < 60; x++)
    {
        block(x, 1);
    }
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(craft->position.y == 2);
    CHECK(game.random.counter == 153U);
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_MoveInlandAfterTheEasternApproachIsBlocked", "[battle][air_support]")
{
    field->scenario = 0x1100;
    for (int y = 10; y < 60; y++)
    {
        block(68, y);
    }
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(craft->position.x == 67);
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_MoveInlandAfterTheWesternApproachIsBlocked", "[battle][air_support]")
{
    field->scenario = 0x1200;
    for (int y = 10; y < 60; y++)
    {
        block(1, y);
    }
    REQUIRE(submit(game, CallAirStrike{}));
    CHECK(craft->position.x == 2);
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_FailWithoutAnOpenApproach", "[battle][air_support]")
{
    for (auto & tile : field->map.tiles.view())
    {
        tile.feature = 0xf0;
    }
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
    CHECK_FALSE(craft->isActive());
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_IgnoreCraftAlreadyInFlight", "[battle][air_support]")
{
    craft->flags &= ~unit_flag::destroyed;
    craft->position = {.x = 22, .y = 10};
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_IgnoreDetachedCraft", "[battle][air_support]")
{
    craft->detached = true;
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_IgnoreCraftWithoutShots", "[battle][air_support]")
{
    craft->shotsRemaining = 0;
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_IgnoreFinishedDetachments", "[battle][air_support]")
{
    REQUIRE(submit(game, battle_order::FinishDetachment{.detachment = 1}));
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
}

TEST_CASE_METHOD(AirSupport, "RecallAirStrike_Should_PreventAnotherAirStrikeByTheSameStrikeCraft", "[battle][air_support]")
{
    REQUIRE(submit(game, CallAirStrike{}));
    REQUIRE(submit(game, RecallAirStrike{}));
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
}

TEST_CASE_METHOD(AirSupport, "RecallAirStrike_Should_ParkTheStrikeCraftOffTheMap", "[battle][air_support]")
{
    REQUIRE(submit(game, CallAirStrike{}));
    REQUIRE(submit(game, RecallAirStrike{}));
    CHECK(craft->position.x == 0);
    CHECK(craft->position.y == -2);
    CHECK_FALSE(craft->isActive());
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_LimitTheComputerToOneAirStrikeInDetachmentMode", "[battle][air_support]")
{
    game.playMode = 1;
    field->armies.front().human = false;
    REQUIRE(submit(game, CallAirStrike{}));
    REQUIRE(submit(game, RecallAirStrike{}));
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::AirStrikeUsed});
}

TEST_CASE_METHOD(AirSupport, "CallAirStrike_Should_RefuseTheComputerWithoutStrikeCraft", "[battle][air_support]")
{
    game.playMode = GENERATE(0, 1);
    CAPTURE(game.playMode);
    field->armies.front().human = false;
    craft->armyIndex = 1;
    CHECK(submit(game, CallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
}

TEST_CASE_METHOD(AirSupport, "RecallAirStrike_Should_RefuseTheComputerWithoutAnActiveAirStrike", "[battle][air_support]")
{
    field->armies.front().human = false;
    CHECK(submit(game, RecallAirStrike{}) == std::unexpected{Rejection::NoFlyer});
}

TEST_CASE_METHOD(AirSupport, "RecallAirStrike_Should_LeaveADetachedFlyerAtItsLastPosition", "[battle][air_support]")
{
    field->armies.front().human = false;
    REQUIRE(submit(game, CallAirStrike{}));
    craft->detached = true;
    REQUIRE(submit(game, RecallAirStrike{}));
    CHECK(field->battle->airStrikeUnit == nullptr);
    CHECK(craft->position.y == 1);
}
