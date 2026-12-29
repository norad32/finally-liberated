#include "battle/combat/damage.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_feedback.hpp"
#include "support/impact.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct Shields : test_support::BattleFeedback
{
    Weapon gun{};

    Shields()
    {
        auto & target = game->session.units.front();
        target.shields = 2;
        target.flags = unit_flag::multipleHits;
    }

    bool intercept(bool apply = true) { return combat::shieldHit(*game, game->session.units.front(), gun, apply); }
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

TEST_CASE_METHOD(test_support::Impact, "Impact_Should_HitFrontArmour_If_ItHasNoShooter", "[battle][damage]")
{
    constexpr uint8_t front = 100;
    std::ranges::fill(foe.armour, decltype(foe.armour)::value_type{0, 0, front, 0, 0});
    gun.penetration = 1;
    target->position.facing = GENERATE(0, 2, 4, 6);
    CHECK(combat::impact(*game, nullptr, *target, gun).result == combat::ImpactResult::Stopped);
}

namespace
{

// A warp missile always rolls on the table of critical hits.
struct Critical : test_support::Impact
{
    static constexpr uint32_t permanent = 0x100U;

    Critical()
    {
        makeTitan();
        titan.flags |= 0x100U;
        titan.count = 6;
    }

    void roll(uint32_t entry)
    {
        std::ranges::fill(titan.damage, entry);
        land(warp).data = WarpShot{.damage = 1};
        resolve();
    }
};

constexpr unsigned driveDisabled = 0x8000U;

} // namespace

TEST_CASE_METHOD(Critical, "CriticalHit_Should_StopTheDrive", "[battle][damage]")
{
    roll(1U);
    CHECK((target->disabledWeaponSlotsAndDrive & driveDisabled) != 0U);
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_PreventRepair_If_DriveDamageIsPermanent", "[battle][damage]")
{
    roll(1U | permanent);
    CHECK((target->markedWeaponSlotsAndDrive & driveDisabled) != 0U);
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DisableListedWeapon", "[battle][damage]")
{
    roll(2U | (3U << 16U));
    CHECK(target->disabledWeaponSlotsAndDrive == (1U << 3U));
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DestroyTitan_If_ReactorFails", "[battle][damage]")
{
    roll(3U | permanent);
    CHECK(destroyed());
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_ShowDamagedPart_If_WeaponIsLost", "[battle][damage]")
{
    roll(2U | permanent | (3U << 16U) | (2U << 24U));
    CHECK(target->damagedSystems == (1U << 2U));
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DamageHull_If_TableListsNoPart", "[battle][damage]")
{
    roll(0U);
    CHECK(target->hitsTaken >= 3);
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DoNothingElse_If_TableListsLuckyEscape", "[battle][damage]")
{
    roll(4U);
    CHECK(((target->hitsTaken == 1) && (target->disabledWeaponSlotsAndDrive == 0U)));
}

// The original reads the tile's column and row as pixels.
TEST_CASE("NextAim_Should_BeDeflectingTile_If_ShotWasDeflected", "[battle][damage]")
{
    const combat::Impact hit{.result = combat::ImpactResult::Stopped, .point = {.x = 100, .y = 200}};
    CHECK(hit.nextAim().x == 100);
    const combat::Impact deflected{
        .result = combat::ImpactResult::Deflected,
        .point = {.x = 100, .y = 200},
        .deflection = TilePosition{.column = 3, .row = 4},
    };
    CHECK(deflected.nextAim().x == 3);
    CHECK(deflected.nextAim().y == 4);
}
