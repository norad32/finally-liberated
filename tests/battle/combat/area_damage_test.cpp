#include "battle/weapons/pulsa_rokkit.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace
{

constexpr int finalPulse = 5;

struct AreaDamage : test_support::TwoUnits
{
    AreaDamage()
    {
        target->flags |= 1U;
        std::ranges::fill(session->map.tiles.view(), Tile{.terrain = board::difficultTerrain});
    }

    void land(Push push)
    {
        push.weapon = &gun;
        landPush(*game, *target, push);
    }

    [[nodiscard]] static bool heard(const std::string & site)
    {
        return std::ranges::any_of(samples, [&site](const auto & sample) { return sample.site == site; });
    }

    [[nodiscard]] bool destroyed() const { return (target->flags & unit_flag::destroyed) != 0U; }
};

} // namespace

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_CrushVehicle_If_FinalMovingBarrageIsNear", "[battle][area-damage]")
{
    land({.state = finalPulse});
    CHECK(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_CrushWholeSquad_If_FinalMovingBarrageIsNear", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays = {1, 1, 1, 1, 1};
    land({.state = finalPulse});
    CHECK(target->squadMemberDelays == std::array<uint8_t, 5>{});
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_SpareSquad_If_ItKeepsItsFeet", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays = {1, 1, 1, 1, 1};
    land({.state = 1, .impactRoll = 2});
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_SpareVehicle_If_ArmourHolds", "[battle][area-damage]")
{
    std::ranges::for_each(foe.armour, [](auto & row) { row.fill(120); });
    land({.state = 1});
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_PlayShieldSound_If_ShieldHolds", "[battle][area-damage]")
{
    target->flags |= unit_flag::titan | unit_flag::multipleHits;
    foe.flags = 0x70U;
    target->shields = 1;
    land({.state = 0});
    CHECK(heard("shield_sound:1"));
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_PlayArmourSound_If_TitanTakesDamage", "[battle][area-damage]")
{
    target->flags |= unit_flag::titan | unit_flag::multipleHits;
    foe.flags = 0x70U;
    foe.hits = 10;
    land({.state = 0});
    CHECK((heard("impact_sound:1") && (target->hitsTaken == 1)));
}

namespace
{

struct Gutbuster : AreaDamage
{
    Weapon shell{
        .key = weapon_key::gutbusterExplosion,
        .flags = weapon_flag::indirectClass,
        .range = 20,
        .penetration = 50,
    };

    void explode(Position tile)
    {
        battle->shots.front() =
            Projectile{.weapon = &shell, .target = -1, .tile = tile, .flight = {.remaining = 1, .sheet = -1}};
        battle->shots.front().area = 10;
        battle->shotCount = 1;
        advanceProjectiles(*game, 1);
    }
};

} // namespace

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_AlwaysHitNeighbours_If_BlastIsLarge", "[battle][area-damage]")
{
    game->random.counter = GENERATE(range(0U, 8U));
    explode(board::adjacent(target->position, 0));
    CHECK(destroyed());
}

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_HitSomeUnitsTwoTilesAway_If_BlastIsLarge", "[battle][area-damage]")
{
    int hits = 0;

    for (uint32_t i = 0; i < 40; i++)
    {
        game->random.counter = i;
        target->flags &= ~unit_flag::destroyed;
        explode({.x = target->position.x, .y = target->position.y - 2});
        hits += static_cast<int>(destroyed());
    }

    CHECK(((hits > 0) && (hits < 40)));
}

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_ShowFiveFlashes_If_BlastIsLarge", "[battle][area-damage]")
{
    explode(target->position);
    CHECK(battle->blastCount == 5);
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_ReportStoppedMotionBeforeLoss_If_VehicleIsCrushed", "[battle][area-damage]")
{
    recordEvents();
    land({.state = finalPulse});
    CHECK(events == std::vector<Event>{battle_event::ActionTraced{.site = "land_push:1", .unitIndex = 1},
                                       battle_event::MotionStopped{.unitIndex = 1},
                                       battle_event::SquadMemberLost{.unitIndex = 1},
                                       battle_event::WreckIgnited{.lossIndex = 0}});
}
