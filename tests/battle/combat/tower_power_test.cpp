#include "battle/combat/tower_power.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <optional>

namespace
{

struct Tower : test_support::TwoUnits
{
    Tower() { type.baseHitChance.front() = 50; }

    void addSquads(int count, int armyIndex = 0, int distance = 3)
    {
        for (int i = 0; i < count; i++)
        {
            add(type, armyIndex, {.x = shooter->position.x, .y = shooter->position.y + distance}).flags |= unit_flag::squad;
        }
    }

    // A tower with a lot of power can explode instead.
    combat::TowerPower power()
    {
        for (uint32_t i = 0; i < 100; i++)
        {
            game->random.counter = i;

            if (const auto result = combat::towerPower(*session, Dice{game->random}, *shooter))
            {
                return *result;
            }
        }

        return {};
    }

    int explosions()
    {
        int count = 0;

        for (uint32_t i = 0; i < 100; i++)
        {
            game->random.counter = i;
            count += combat::towerPower(*session, Dice{game->random}, *shooter) ? 0 : 1;
        }

        return count;
    }
};

} // namespace

TEST_CASE_METHOD(Tower, "TowerPower_Should_Grow_If_MoreSquadsAreNearby", "[battle][combat]")
{
    struct Case
    {
        int squads;
        int shots;
        int chance;
        int strength;
    };

    const auto expected = GENERATE(Case{0, 2, 20, 60},
                                   Case{1, 1, 10, 40},
                                   Case{5, 1, 10, 40},
                                   Case{6, 2, 20, 60},
                                   Case{11, 3, 30, 80},
                                   Case{16, 4, 40, 100},
                                   Case{21, 6, 50, 120},
                                   Case{26, 8, 50, 120});
    addSquads(expected.squads);
    const combat::TowerPower result = power();
    CHECK(result.shots == expected.shots);
    CHECK(result.chance == expected.chance);
    CHECK(result.strength == expected.strength);
}

TEST_CASE_METHOD(Tower, "TowerPower_Should_IgnoreUnits_If_FarAwayOrHostile", "[battle][combat]")
{
    addSquads(6, 0, 7);
    addSquads(6, 1);
    addSquads(1);
    CHECK(power().shots == 1);
}

TEST_CASE_METHOD(Tower, "TowerPower_Should_SometimesExplode_If_TwentySquadsAreNearby", "[battle][combat]")
{
    addSquads(19);
    CHECK(explosions() == 0);
    addSquads(1);
    CHECK(explosions() > 5);
    CHECK(explosions() < 40);
}
