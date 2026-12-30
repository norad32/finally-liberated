#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

std::array<int, 3> position(const Flight & shot, int frame)
{
    const FlightPoint at = projectilePosition(shot, frame);
    return {at.point.x, at.point.y, at.height};
}

struct FallingUnit
{
    std::unique_ptr<Battlefield> field = std::make_unique<Battlefield>();
    BattleGame game{.battlefield = *field};
    UnitTiming timing;
    UnitType type{.flags = unit_type_flag::vehicle};
    Weapon pulse{};

    FallingUnit()
    {
        field->battle = std::make_unique<Battle>();
        field->count = 1;
        field->units.front().unitType = &type;
        field->units.front().timing = &timing;
        field->battle->pushCount = 1;
        field->battle->pushes.front() = {
            .weapon = &pulse,
            .state = 5,
            .distance = 3,
            .flight = {.steps = 2},
            .drop = Drop{.delay = {}},
        };
    }
};

} // namespace

TEST_CASE("ProjectilePosition_Should_StartAtMuzzle_If_FrameIsZero", "[battle][flight]")
{
    const Flight shot{.x = 17, .y = -23, .dx = -53, .dy = 22, .height = 19};
    CHECK(position(shot, 0) == std::array{17, -23, 19});
}

TEST_CASE("ProjectilePosition_Should_KeepHeight_If_TravelIsZero", "[battle][flight]")
{
    const Flight shot{.x = -10, .y = 11, .height = 37};
    CHECK(position(shot, 3) == std::array{-10, 11, 37});
}

TEST_CASE("ProjectilePosition_Should_PreserveRoundingOnWestboundFlight", "[battle][flight]")
{
    const Flight shot{.x = 17, .y = -23, .dx = -53, .dy = 22, .height = 19};
    CHECK(position(shot, 1) == std::array{-3, -14, 15});
}

TEST_CASE("ProjectilePosition_Should_UseMovingBarrageHeightAndStride", "[battle][flight]")
{
    const Flight shot{
        .x = 10,
        .y = 75,
        .dx = 20,
        .dy = -50,
        .height = 30,
        .endHeight = 16,
        .travelStep = Flight::movingBarrageStep,
    };
    CHECK(position(shot, 1) == std::array{20, 50, 23});
}

TEST_CASE("ProjectilePosition_Should_UseDropStride_If_UnitFalls", "[battle][flight]")
{
    const Flight shot{.dx = 30, .dy = 10, .height = 8, .endHeight = 16, .travelStep = Flight::dropStep};
    CHECK(position(shot, 2) == std::array{30, 10, 16});
}

TEST_CASE("ProjectilePosition_Should_UseExplicitStrideAndEndHeight_If_MissileIsLaunched", "[battle][flight]")
{
    const Flight shot{.dx = 48, .dy = -12, .height = 36, .endHeight = 12, .travelStep = 12};
    CHECK(position(shot, 1) == std::array{12, -3, 30});
}

TEST_CASE_METHOD(FallingUnit, "AdvanceMovingBarrages_Should_LandOnLastDriveFrameBoundary", "[battle][flight]")
{
    timing.drive.front().front() = {.steps = {{{.ms = 8}, {.ms = 12}}}, .count = 2};
    advanceMovingBarrages(game, 19);
    REQUIRE(field->battle->pushCount == 1);
    advanceMovingBarrages(game, 1);
    CHECK(field->battle->pushCount == 0);
}

TEST_CASE_METHOD(FallingUnit,
                 "AdvanceMovingBarrages_Should_LandWithSquadLeader_If_SquadMemberIsStillFalling",
                 "[battle][flight]")
{
    timing.walk.front() = {.steps = {{{.ms = 10}}}, .count = 1};
    type.flags = unit_type_flag::infantry;
    auto & squad = field->units.front();
    squad.flags = unit_flag::squad;
    squad.squadMemberDelays = {8, 0, 0, 0, 1};
    advanceMovingBarrages(game, 21);
    REQUIRE(field->battle->pushCount == 1);
    advanceMovingBarrages(game, 1);
    CHECK(field->battle->pushCount == 0);
}
