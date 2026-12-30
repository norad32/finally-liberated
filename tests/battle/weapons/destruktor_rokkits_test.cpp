#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "support/impact.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

using test_support::Impact;

TEST_CASE_METHOD(Impact, "Fire_Should_GiveDestruktorRokkitsRandomBlast", "[battle][weapons]")
{
    struct BlastRoll
    {
        uint32_t counter;
        int area;
    };
    const auto roll = GENERATE(BlastRoll{0, 0}, BlastRoll{6, 2}, BlastRoll{3, 4}, BlastRoll{1, 6}, BlastRoll{7, 8});
    CAPTURE(roll.counter);
    gun.flags = destruktorRokkits;
    shooter->position.facing = board::standing(4);
    game->random.counter = roll.counter;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == (roll.area == 0 ? 0 : 1));
    if (roll.area != 0)
    {
        CHECK(battle->shots.front().area == roll.area);
    }
}

TEST_CASE_METHOD(Impact, "Fire_Should_CancelTheDestruktorBlastOnlyOnDeflection", "[battle][weapons]")
{
    const bool protectedTile = GENERATE(false, true);
    const auto counter = GENERATE(7U, 8U);
    CAPTURE(protectedTile, counter);
    gun.flags = destruktorRokkits;
    shooter->position.facing = board::standing(4);
    target->position.y = 11;
    battle->deflectorShields = true;
    Tile * tile = mapTile(session->map, 10, 11);
    REQUIRE(tile);
    tile->feature = protectedTile ? 8 : 0;
    game->random.counter = counter;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().area == (protectedTile && (counter == 7U) ? 0 : 8));
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_HitUnitsNearby_If_DestruktorRokkitLands", "[battle][weapons]")
{
    // Neighbours are hit half of the time.
    Unit & neighbour = add(foe, 1, {.x = target->position.x, .y = target->position.y + 1});
    int hits = 0;

    for (uint32_t i = 0; i < 100; i++)
    {
        neighbour.flags &= ~unit_flag::destroyed;
        neighbour.detached = false;
        land(destruktorRokkits).area = 10;
        resolve();
        hits += (neighbour.flags & unit_flag::destroyed) != 0U ? 1 : 0;
    }

    CHECK(hits > 0);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_HitWithoutBlast_If_DestruktorRokkitWasDeflected", "[battle][weapons]")
{
    land(destruktorRokkits).land(combat::ImpactResult::Penetrated);
    resolve();
    CHECK(destroyed());
    CHECK(battle->blastCount == 0);
}
