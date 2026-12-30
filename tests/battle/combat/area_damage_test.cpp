#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstdint>
#include <string>
#include <utility>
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
        battle->pushes.at(1) = push;
        battle->pushCount = 1;
        advanceMovingBarrages(*game, 1);
        advanceMovingBarrages(*game, 1);
        REQUIRE(battle->pushCount == 0);
    }

    [[nodiscard]] static bool heard(const std::string & site)
    {
        return std::ranges::any_of(samples, [&site](const auto & sample) { return sample.site == site; });
    }

    [[nodiscard]] bool destroyed() const { return (target->flags & unit_flag::destroyed) != 0U; }
};

} // namespace

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_CrushVehicle_If_FinalMovingBarrageIsNear", "[battle][area-damage]")
{
    land({.state = finalPulse});
    CHECK(destroyed());
}

TEST_CASE_METHOD(AreaDamage,
                 "AdvanceMovingBarrages_Should_CrushWholeSquad_If_FinalMovingBarrageIsNear",
                 "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays = {1, 1, 1, 1, 1};
    land({.state = finalPulse});
    CHECK(target->squadMemberDelays == std::array<uint8_t, 5>{});
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_SpareSquad_If_ItKeepsItsFeet", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays = {1, 1, 1, 1, 1};
    land({.state = 1, .impactRoll = 2});
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_RemoveOneRiderInTheFinalPulse", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::cavalry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays.fill(1);
    land({.state = finalPulse});
    CHECK(std::ranges::count(target->squadMemberDelays, 0) == 1);
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_RemoveTheWholeSquadWhenItFalls", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays.fill(1);
    land({.state = 1, .impactRoll = 1});
    CHECK(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_SpareInfantryMissedAtTheOuterEdge", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays.fill(1);
    land({.state = finalPulse, .distance = 3, .hit = 1});
    CHECK(target->squadMemberDelays == std::array<uint8_t, 5>{1, 1, 1, 1, 1});
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_SpareVehicle_If_ArmourHolds", "[battle][area-damage]")
{
    std::ranges::for_each(foe.armour, [](auto & row) { row.fill(120); });
    land({.state = 1});
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_PlayShieldSound_If_ShieldHolds", "[battle][area-damage]")
{
    target->flags |= unit_flag::titan | unit_flag::multipleHits;
    foe.flags = 0x70U;
    target->shields = 1;
    land({.state = 0});
    CHECK(heard("shield_sound:1"));
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_PlayArmourSound_If_TitanTakesDamage", "[battle][area-damage]")
{
    target->flags |= unit_flag::titan | unit_flag::multipleHits;
    foe.flags = 0x70U;
    foe.hits = 10;
    land({.state = 0});
    CHECK((heard("impact_sound:1") && (target->hitsTaken == 1)));
}

TEST_CASE_METHOD(AreaDamage,
                 "AdvanceMovingBarrages_Should_TestArmourOnlyOnTheOuterEdgeOfTheFinalPulse",
                 "[battle][area-damage]")
{
    const int distance = GENERATE(1, 2, 3);
    CAPTURE(distance);
    for (auto & row : foe.armour)
    {
        row.fill(120);
    }
    land({.state = finalPulse, .distance = distance, .hit = 2});
    CHECK(destroyed() == (distance < 3));
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_MissOnTheFirstTwoFacesAtTheOuterEdge", "[battle][area-damage]")
{
    const int hit = GENERATE(0, 1, 2, 4, 5);
    CAPTURE(hit);
    land({.state = finalPulse, .distance = 3, .hit = hit});
    CHECK(destroyed() == ((hit == 2) || (hit == 4)));
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_HitATitanSixTimesInTheFinalPulse", "[battle][area-damage]")
{
    target->flags |= unit_flag::titan | unit_flag::multipleHits;
    foe.flags = 0x70U;
    foe.hits = 10;
    land({.state = finalPulse, .distance = 2});
    CHECK(target->hitsTaken == 6);
}

TEST_CASE_METHOD(AreaDamage, "AdvanceMovingBarrages_Should_SpareADetachedUnitDuringTheDrop", "[battle][area-damage]")
{
    target->detached = true;
    land({.state = finalPulse});
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(AreaDamage,
                 "AdvanceMovingBarrages_Should_WaitForTheFallingVehicleToLandBeforeCrushingIt",
                 "[battle][area-damage]")
{
    auto & drive = timing->drive.front().front();
    drive.count = 1;
    drive.steps.front().ms = 10;
    battle->pushes.at(1) = {.weapon = &gun, .state = finalPulse, .pause = 850, .flight = {.steps = 2}};
    battle->pushCount = 1;
    advanceMovingBarrages(*game, 850);
    advanceMovingBarrages(*game, 1);
    advanceMovingBarrages(*game, 20);
    REQUIRE_FALSE(destroyed());
    advanceMovingBarrages(*game, 1);
    CHECK(destroyed());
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
    const auto counter = GENERATE(0U, 3U);
    CAPTURE(counter);
    game->random.counter = counter;
    explode({.x = target->position.x, .y = target->position.y - 2});
    CHECK(destroyed() == (counter == 3));
}

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_HitEachSurvivingSquadMemberAtFullStrength", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays = {1, 0, 1, 0, 1};
    explode(target->position);
    CHECK(destroyed());
    CHECK(battle->lossCount == 3);
}

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_SpendOneVoidShieldBeforeDamagingTheHull", "[battle][area-damage]")
{
    const int shields = GENERATE(0, 1, 2);
    CAPTURE(shields);
    target->flags |= unit_flag::titan | unit_flag::multipleHits;
    foe.flags = 0x70U;
    foe.hits = 5;
    target->shields = shields;
    explode(target->position);
    CHECK(target->shieldsDown == (shields == 0 ? 0 : 1));
    CHECK(target->hitsTaken == (shields == 0 ? 1 : 0));
}

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_OmitFlashesBeyondTheWesternEdge", "[battle][area-damage]")
{
    explode({.x = 0, .y = 10});
    CHECK(battle->blastCount == 3);
}

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_KeepResolvingHitsWhenTheLastFlashSlotFills", "[battle][area-damage]")
{
    battle->blastCount = static_cast<int>(battle->blasts.size()) - 1;
    for (Blast & blast : battle->blasts)
    {
        blast.remaining = 100;
    }
    explode(target->position);
    CHECK(std::cmp_equal(battle->blastCount, battle->blasts.size()));
    CHECK(destroyed());
}

TEST_CASE_METHOD(Gutbuster, "AdvanceProjectiles_Should_ShowFiveFlashes_If_BlastIsLarge", "[battle][area-damage]")
{
    explode(target->position);
    CHECK(battle->blastCount == 5);
}

TEST_CASE_METHOD(AreaDamage,
                 "AdvanceMovingBarrages_Should_ReportStoppedMotionBeforeLoss_If_VehicleIsCrushed",
                 "[battle][area-damage]")
{
    recordEvents();
    land({.state = finalPulse});
    CHECK(events == std::vector<Event>{battle_event::ActionTraced{.site = "land_push:1", .unitIndex = 1},
                                       battle_event::MotionStopped{.unitIndex = 1},
                                       battle_event::SquadMemberLost{.unitIndex = 1},
                                       battle_event::WreckIgnited{.lossIndex = 0}});
}
