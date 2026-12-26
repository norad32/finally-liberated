#include "fl/battle/effects.hpp"
#include "fl/game.hpp"
#include "fl/render/sprites.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

std::array<int, 3> position(const Projectile & shot, int frame)
{
    int x{};
    int y{};
    int height{};
    projectilePosition(&shot, frame, &x, &y, &height);
    return {x, y, height};
}

} // namespace

TEST_CASE("ProjectilePosition_Should_StartAtMuzzle_If_FrameIsZero", "[battle][flight]")
{
    const Projectile shot{.x = 17, .y = -23, .dx = -53, .dy = 22, .height = 19};
    CHECK(position(shot, 0) == std::array{17, -23, 19});
}

TEST_CASE("ProjectilePosition_Should_KeepHeight_If_TravelIsZero", "[battle][flight]")
{
    const Projectile shot{.x = -10, .y = 11, .height = 37};
    CHECK(position(shot, 3) == std::array{-10, 11, 37});
}

TEST_CASE("ProjectilePosition_Should_PreserveRoundingOnWestboundFlight", "[battle][flight]")
{
    const Projectile shot{.x = 17, .y = -23, .dx = -53, .dy = 22, .height = 19};
    CHECK(position(shot, 1) == std::array{-3, -14, 15});
}

TEST_CASE("ProjectilePosition_Should_UsePulseHeightAndStride", "[battle][flight]")
{
    const Projectile shot{.x = 10, .y = 75, .dx = 20, .dy = -50, .height = 30, .pulsa = true};
    CHECK(position(shot, 1) == std::array{20, 50, 23});
}

TEST_CASE("ProjectilePosition_Should_DoubleLandingHeight_If_Dropping", "[battle][flight]")
{
    const Projectile shot{.dx = 30, .dy = 10, .height = 8, .dropping = true};
    CHECK(position(shot, 2) == std::array{30, 10, 16});
}

TEST_CASE("ProjectilePosition_Should_UseExplicitStrideAndEndHeight_If_MissileIsLaunched", "[battle][flight]")
{
    const Projectile shot{.dx = 48, .dy = -12, .height = 36, .missile = Missile::Barrage, .endHeight = 12, .travelStep = 12};
    CHECK(position(shot, 1) == std::array{12, -3, 30});
}

TEST_CASE("AdvanceDrop_Should_LandOnLastDriveFrameBoundary", "[battle][flight]")
{
    auto art = std::make_unique<UnitArt>();
    auto & drive = art->drive.front().front();
    drive.front().count = 1;
    drive.front().duration = 8;
    drive.at(1).count = 1;
    drive.at(1).duration = 12;
    const Unit unit{.art = art.get()};
    Projectile shot{.steps = 2};
    REQUIRE(advanceDrop(&unit, &shot, 19));
    CHECK_FALSE(advanceDrop(&unit, &shot, 1));
}

TEST_CASE("AdvanceDrop_Should_LandWithLeader_If_SquadMemberIsStillFalling", "[battle][flight]")
{
    auto art = std::make_unique<UnitArt>();
    auto & step = art->walk.front().front();
    step.count = 1;
    step.duration = 10;
    const Unit unit{.art = art.get(), .flags = unit_flag::squad, .memberDelays = {8, 0, 0, 0, 1}};
    Projectile shot{.steps = 2};
    REQUIRE(advanceDrop(&unit, &shot, 21));
    CHECK_FALSE(advanceDrop(&unit, &shot, 1));
}
