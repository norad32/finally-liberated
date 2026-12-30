#include "fl/battle/battle_activity.hpp"
#include "fl/battle/deflector_shield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct Deflection : test_support::Impact
{
    Deflection()
    {
        shooter->target = 1;
        battle->activity.awaitImpact();
        battle->deflectorShields = true;
    }

    void deflect(int area)
    {
        auto & shot = land();
        shot.area = area;
        shot.redirected = true;
        advanceProjectiles(*game, 1);
    }

    [[nodiscard]] Tile & tile(int x, int y) const
    {
        Tile * result = mapTile(session->map, x, y);
        REQUIRE(result);
        return *result;
    }
};

} // namespace

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_ReleaseADeflectedShotBeyondItsRange", "[battle][impact]")
{
    gun.range = 3;
    deflect(1);
    CHECK(battle->shotCount == 0);
    CHECK(battle->trailCount == 1);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_ScatterAnAreaShotAtItsRangeLimit", "[battle][impact]")
{
    gun.range = 4;
    game->random.counter = 8;
    deflect(1);
    REQUIRE(battle->shotCount == 1);
    const auto & shot = battle->shots.front();
    CHECK(shot.tile.x == 16);
    CHECK(shot.tile.y == 14);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_FollowTheNewAreaAfterDeflection", "[battle][impact]")
{
    game->random.counter = 0;
    deflect(1);
    REQUIRE(battle->activity.is(BattleActivity::FollowingShotToTile));
    CHECK(battle->areaFocus.x == 10);
    CHECK(battle->areaFocus.y == 4);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_KeepScatteredShotsOnTheMap", "[battle][impact]")
{
    game->random.counter = 1;
    deflect(1);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.x == 0);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_TestAnAreaShotAgainstTheNextDeflectorShield", "[battle][impact]")
{
    struct Example
    {
        uint32_t counter;
        int row;
        bool redirected;
    };
    const auto example = GENERATE(Example{9, 12, false}, Example{19, 12, true});
    CAPTURE(example.counter);
    game->random.counter = example.counter;
    tile(10, example.row).feature = 8;
    deflect(1);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().redirected == example.redirected);
}

TEST_CASE_METHOD(Deflection,
                 "AdvanceProjectiles_Should_FollowTheDragsterOnly_If_TheSecondShieldSourceIsFound",
                 "[battle][impact]")
{
    const int column = GENERATE(12, 14);
    const bool wreck = GENERATE(false, true);
    CAPTURE(column, wreck);
    const UnitType dragster{.key = unit_key::dragster, .flags = unit_type_flag::vehicle};
    Unit & source = add(dragster, 1, {.x = column, .y = 12});
    rebuildDeflectorShields(*session);
    if (wreck)
    {
        source.flags |= unit_flag::destroyed;
    }
    game->random.counter = 19;
    deflect(1);
    REQUIRE(battle->shotCount == 1);
    REQUIRE(battle->shots.front().redirected);
    CHECK(battle->shots.front().target == ((column == 12 || wreck) ? 1 : 2));
}

TEST_CASE_METHOD(Deflection, "RebuildDeflectorShields_Should_ClipTheFieldAtTheWesternEdge", "[battle][impact]")
{
    const UnitType dragster{.key = unit_key::dragster, .flags = unit_type_flag::vehicle};
    add(dragster, 1, {.x = 0, .y = 10});
    rebuildDeflectorShields(*session);
    CHECK((tile(4, 10).feature & 8U) != 0U);
    CHECK((tile(6, 10).feature & 8U) == 0U);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_EndTheReaction_If_ADeflectedShotHitsNothing", "[battle][impact]")
{
    battle->reacting = true;
    game->random.counter = 8;
    deflect(0);
    CHECK_FALSE(battle->reacting);
    CHECK(battle->activity.idle());
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_RedirectDirectFireToTheFirstBystander", "[battle][impact]")
{
    game->random.counter = 8;
    add(foe, 1, {.x = 16, .y = 14});
    add(foe, 1, {.x = 18, .y = 14});
    tile(16, 14).secondary = 2;
    tile(18, 14).secondary = 2;
    deflect(0);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().target == 2);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_IgnoreAnEmptyTileWithAnOldOccupancyMark", "[battle][impact]")
{
    game->random.counter = 8;
    tile(16, 14).secondary = 2;
    deflect(0);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_RedirectDirectFireAgainAtASecondShield", "[battle][impact]")
{
    game->random.counter = 22;
    tile(12, 14).feature = 8;
    tile(16, 14).feature = 8;
    deflect(0);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().redirected);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_ReleaseDirectFire_If_TheSecondShieldStopsIt", "[battle][impact]")
{
    game->random.counter = 8;
    tile(16, 14).feature = 8;
    deflect(0);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_ResumeThePreviousActivityForANearbyBystander", "[battle][impact]")
{
    game->random.counter = 0;
    add(foe, 1, {.x = 10, .y = 13});
    tile(10, 13).secondary = 2;
    deflect(0);
    REQUIRE(battle->shotCount == 1);
    REQUIRE(battle->shots.front().target == 2);
    CHECK(battle->activity.is(BattleActivity::AwaitingImpact));
}

TEST_CASE_METHOD(Deflection, "AdvanceProjectiles_Should_LeaveTheShieldAfterSevenCoveredTiles", "[battle][impact]")
{
    game->random.counter = 0;
    for (int row = 7; row <= 13; row++)
    {
        tile(10, row).feature = 8;
    }
    add(foe, 1, {.x = 10, .y = 6});
    tile(10, 6).secondary = 2;
    deflect(0);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().target == 2);
}
