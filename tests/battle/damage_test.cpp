#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/battle_feedback.hpp"
#include <catch2/catch_test_macros.hpp>

namespace
{

struct Shields : test_support::BattleFeedback
{
    Weapon gun{};

    Shields()
    {
        auto & target = game->session.units.front();
        target.capacity = 2;
        target.flags = unit_flag::shielded;
    }

    bool intercept(bool apply = true)
    {
        return combat_effects::shieldHit(game.get(), &game->session.units.front(), &gun, apply);
    }
};

} // namespace

TEST_CASE_METHOD(Shields, "ShieldHit_Should_LeaveLastShieldAvailable_If_PreviewingHit", "[battle][damage]")
{
    REQUIRE(intercept());
    REQUIRE(intercept(false));
    CHECK(intercept());
}

TEST_CASE_METHOD(Shields, "ShieldHit_Should_LetNextShotThrough_If_BothShieldsWereSpent", "[battle][damage]")
{
    REQUIRE(intercept());
    REQUIRE(intercept());
    CHECK_FALSE(intercept());
}

TEST_CASE_METHOD(Shields, "ShieldHit_Should_DropAllShields_If_HitByWeapon1026", "[battle][damage]")
{
    gun.key = 1026;
    REQUIRE(intercept());
    CHECK_FALSE(intercept(false));
}
