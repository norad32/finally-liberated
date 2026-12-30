#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <variant>

namespace
{

struct Tower : test_support::TwoUnits
{
    Tower()
    {
        gun.flags = weapon_flag::effectClass | weapon_flag::weirdboyTower;
        type.baseHitChance.front() = 50;
        shooter->position.facing = board::standing(4);
    }

    void addSquads(int count, int armyIndex = 0, int distance = 3)
    {
        for (int i = 0; i < count; i++)
        {
            add(type, armyIndex, {.x = shooter->position.x, .y = shooter->position.y + distance}).flags |= unit_flag::squad;
        }
    }

    const Projectile & fire(uint32_t counter = 0)
    {
        game->random.counter = counter;
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
        REQUIRE(battle->shotCount > 0);
        return battle->shots.front();
    }
};

} // namespace

TEST_CASE_METHOD(Tower, "Fire_Should_IncreaseTheTowerVolleyInStepsOfFiveSquads", "[battle][combat]")
{
    struct Case
    {
        int squads;
        int shots;
    };

    const auto expected = GENERATE(Case{0, 2},
                                   Case{1, 1},
                                   Case{5, 1},
                                   Case{6, 2},
                                   Case{10, 2},
                                   Case{11, 3},
                                   Case{15, 3},
                                   Case{16, 4},
                                   Case{20, 4},
                                   Case{21, 6},
                                   Case{25, 6},
                                   Case{26, 8});
    CAPTURE(expected.squads);
    addSquads(expected.squads);
    fire();
    CHECK(battle->shotCount == expected.shots);
}

TEST_CASE_METHOD(Tower, "Fire_Should_HitAtTheTowersAccuracyLimitButMissOneAbove", "[battle][combat]")
{
    struct Roll
    {
        int squads;
        int chance;
        uint32_t atLimit;
        uint32_t above;
    };
    const auto roll = GENERATE(Roll{0, 20, 28, 207},
                               Roll{1, 10, 71, 56},
                               Roll{6, 20, 22, 201},
                               Roll{11, 30, 167, 105},
                               Roll{16, 40, 71, 9},
                               Roll{21, 50, 215, 21},
                               Roll{26, 50, 210, 16});
    const bool above = GENERATE(false, true);
    CAPTURE(roll.squads, roll.chance, above);
    addSquads(roll.squads);
    const Projectile & shot = fire(above ? roll.above : roll.atLimit);
    CHECK(shot.result == (above ? combat::ImpactResult::None : combat::ImpactResult::Penetrated));
}

TEST_CASE_METHOD(Tower, "Fire_Should_PenetrateArmourUpToTheTowersStrength", "[battle][combat]")
{
    struct Hit
    {
        int squads;
        int strength;
        uint32_t counter;
        int armour;
    };
    const auto hit = GENERATE(Hit{0, 60, 28, 79},
                              Hit{1, 40, 71, 40},
                              Hit{6, 60, 22, 79},
                              Hit{11, 80, 167, 94},
                              Hit{16, 100, 71, 107},
                              Hit{21, 120, 215, 117},
                              Hit{26, 120, 210, 117});
    const int extra = GENERATE(0, 1);
    CAPTURE(hit.squads, hit.strength, extra);
    addSquads(hit.squads);
    foe.armour.front() = {0, 5, static_cast<uint8_t>(hit.armour + extra)};
    CHECK(fire(hit.counter).result == (extra == 0 ? combat::ImpactResult::Penetrated : combat::ImpactResult::Stopped));
}

TEST_CASE_METHOD(Tower, "Fire_Should_IgnoreDistantAndHostileSquadsWhenChargingTheTower", "[battle][combat]")
{
    addSquads(6, 0, 7);
    addSquads(6, 1);
    addSquads(1, 0, 6);
    fire();
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Tower, "Fire_Should_OverloadOnlyOnAFailedRollAtFortyPowerOrMore", "[battle][combat]")
{
    const int squads = GENERATE(19, 20, 21);
    const bool failed = GENERATE(false, true);
    CAPTURE(squads, failed);
    addSquads(squads);
    const auto counter = static_cast<uint32_t>((failed ? 27 : 26) - squads);
    CHECK(std::holds_alternative<TowerOverload>(fire(counter).data) == (failed && (squads >= 20)));
}

TEST_CASE_METHOD(Tower, "Fire_Should_UseOnePointFromAMultiHitAllyEvenIfItIsATitan", "[battle][combat]")
{
    const int squads = GENERATE(4, 5);
    CAPTURE(squads);
    add(type, 0, {.x = 12, .y = 10}).flags |= unit_flag::multipleHits | unit_flag::titan;
    addSquads(squads);
    fire(1);
    CHECK(battle->shotCount == (squads == 4 ? 1 : 2));
}

TEST_CASE_METHOD(Tower, "Fire_Should_DrawBetweenOneAndFivePowerFromATitan", "[battle][combat]")
{
    const auto counter = GENERATE(0U, 7U);
    CAPTURE(counter);
    add(type, 0, {.x = 12, .y = 10}).flags |= unit_flag::titan;
    addSquads(4);
    fire(counter);
    CHECK(battle->shotCount == (counter == 0 ? 1 : 2));
}

TEST_CASE_METHOD(Tower, "Fire_Should_DelayAnOverloadUntilAfterTheChargeAnimation", "[battle][combat]")
{
    addSquads(20);
    timing->charge.fill({.ms = {30, 40}, .count = 2});
    REQUIRE(std::holds_alternative<TowerOverload>(fire(7).data));
    advanceProjectiles(*game, 2669);
    REQUIRE_FALSE(shooter->isDestroyed());
    advanceProjectiles(*game, 1);
    CHECK(shooter->isDestroyed());
}
