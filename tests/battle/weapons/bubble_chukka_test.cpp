#include "battle/weapons/firing.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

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
        shooter->shotsRemaining = 1;
        return fireBank(*game, *shooter, *target, 0, false);
    }

    [[nodiscard]] static bool isInForceBubble(const Unit & unit) { return (unit.flags & unit_flag::inForceBubble) != 0U; }
};

} // namespace

TEST_CASE_METHOD(ForceBubble, "FireBank_Should_PutTargetInForceBubble_If_ChukkaFires", "[battle][weapons]")
{
    type.weapon.front() = &chukka;
    int forceBubbles = 0;

    for (int i = 0; i < 200; i++)
    {
        target->flags &= ~unit_flag::inForceBubble;
        REQUIRE(fire());
        forceBubbles += isInForceBubble(*target) ? 1 : 0;
    }

    // Two chances of one in four each.
    CHECK(forceBubbles > 60);
    CHECK(forceBubbles < 120);
    CHECK_FALSE(target->isDestroyed());
}

TEST_CASE_METHOD(ForceBubble, "FireBank_Should_FireNothing_If_ChukkaTargetsInfantry", "[battle][weapons]")
{
    type.weapon.front() = &chukka;
    makeSquad();
    CHECK_FALSE(fire());
    CHECK(battle->shotCount == 0);
    CHECK(shooter->shotsRemaining == 0);
}

TEST_CASE_METHOD(ForceBubble, "FireBank_Should_HitShooter_If_ItIsInForceBubble", "[battle][weapons]")
{
    type.baseHitChance.front() = 0;
    shooter->flags |= unit_flag::inForceBubble;
    REQUIRE(fire());
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().target == 0);
    CHECK(battle->shots.front().result == combat::ImpactResult::Penetrated);
    CHECK_FALSE(isInForceBubble(*shooter));
}

TEST_CASE_METHOD(ForceBubble, "FireBank_Should_HitTargetAgain_If_ForceBubbleIsGone", "[battle][weapons]")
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
    REQUIRE(fireAtLocation(*game, target->position));
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.x == shooter->position.x);
    CHECK(battle->shots.front().tile.y == shooter->position.y);
}
