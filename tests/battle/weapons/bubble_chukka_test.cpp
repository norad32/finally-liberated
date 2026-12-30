#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace
{

struct ForceBubble : test_support::Impact
{
    Weapon chukka{.key = weapon_key::bubbleChukka, .range = 20, .rateOfFire = 1};

    ForceBubble()
    {
        shooter->position.facing = board::standing(4);
        type.weaponsInSlot.front() = 1;
    }

    bool fire()
    {
        battle->shotCount = 0;
        battle->activity.rest();
        shooter->shotsRemaining = 1;
        return submit(*game, battle_order::Fire{.target = 1}).has_value();
    }

    [[nodiscard]] static bool isInForceBubble(const Unit & unit) { return (unit.flags & unit_flag::inForceBubble) != 0U; }
};

} // namespace

TEST_CASE_METHOD(ForceBubble, "Fire_Should_PutTargetInForceBubble_If_EitherChukkaRollSucceeds", "[battle][weapons]")
{
    type.weapon.front() = &chukka;
    // The first roll succeeds at 0, the second at 1 and neither at 3.
    const auto counter = GENERATE(0U, 1U, 3U);
    CAPTURE(counter);
    game->random.counter = counter;
    REQUIRE(fire());
    CHECK(isInForceBubble(*target) == (counter != 3U));
    CHECK_FALSE(target->isDestroyed());
}

TEST_CASE_METHOD(ForceBubble, "Fire_Should_FireNothing_If_ChukkaTargetsInfantry", "[battle][weapons]")
{
    type.weapon.front() = &chukka;
    makeSquad();
    CHECK_FALSE(fire());
    CHECK(battle->shotCount == 0);
    CHECK(shooter->shotsRemaining == 0);
}

TEST_CASE_METHOD(ForceBubble, "AdvanceProjectiles_Should_LeaveTheForceBubbleInPlaceWhenTheBeamEnds", "[battle][weapons]")
{
    type.weapon.front() = &chukka;
    game->random.counter = 0;
    REQUIRE(fire());
    REQUIRE(isInForceBubble(*target));
    REQUIRE(battle->shotCount > 0);
    finishVolley();
    CHECK(isInForceBubble(*target));
    CHECK_FALSE(target->isDestroyed());
}

TEST_CASE_METHOD(ForceBubble, "Fire_Should_HitShooter_If_ItIsInForceBubble", "[battle][weapons]")
{
    type.baseHitChance.front() = 0;
    shooter->flags |= unit_flag::inForceBubble;
    REQUIRE(fire());
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().target == 0);
    CHECK(battle->shots.front().result == combat::ImpactResult::Penetrated);
    CHECK_FALSE(isInForceBubble(*shooter));
}

TEST_CASE_METHOD(ForceBubble, "Fire_Should_ForceOnlyTheFirstHitOfABurstInsideAForceBubble", "[battle][weapons]")
{
    makeSquad();
    type.flags = unit_type_flag::vehicle;
    type.baseHitChance.front() = 0;
    gun.rateOfFire = 3;
    game->random.counter = 1;
    shooter->flags |= unit_flag::inForceBubble;
    REQUIRE(fire());
    REQUIRE(battle->shotCount == 1);
    const auto & shot = battle->shots.front();
    REQUIRE(shot.target == 0);
    CHECK(shot.hits == 1);
}

TEST_CASE_METHOD(ForceBubble, "Fire_Should_HitTargetAgain_If_ForceBubbleIsGone", "[battle][weapons]")
{
    shooter->flags |= unit_flag::inForceBubble;
    REQUIRE(fire());
    REQUIRE(fire());
    CHECK(battle->shots.front().target == 1);
}

TEST_CASE_METHOD(ForceBubble, "FireAtLocation_Should_HitOwnTile_If_ShooterIsInForceBubble", "[battle][weapons]")
{
    gun.flags = weapon_flag::indirectClass;
    shooter->flags |= unit_flag::inForceBubble;
    REQUIRE(submit(*game, battle_order::FireAtLocation{.tile = target->position}));
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.x == shooter->position.x);
    CHECK(battle->shots.front().tile.y == shooter->position.y);
}
