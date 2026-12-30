#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct Gunnery : test_support::Impact
{
    Gunnery()
    {
        shooter->position.facing = board::standing(4);
        type.baseHitChance.front() = 120;
        gun.flags = weapon_flag::ignoresCover;
    }

    void protect(int row)
    {
        battle->deflectorShields = true;
        Tile * tile = mapTile(session->map, 10, row);
        REQUIRE(tile);
        tile->feature = 8;
    }

    const Projectile & fire(uint32_t counter = 0)
    {
        game->random.counter = counter;
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
        REQUIRE(battle->shotCount > 0);
        return battle->shots.front();
    }
};

struct Shields : Gunnery
{
    Shields()
    {
        makeTitan();
        titan.shieldType = shield_type::voidShield;
        target->shields = 2;
    }
};

} // namespace

TEST_CASE_METHOD(Shields, "Fire_Should_LeaveLastShieldAvailable_If_PreviewingHit", "[battle][damage]")
{
    target->shieldsDown = 1;
    REQUIRE(fire().result == combat::ImpactResult::Intercepted);
    REQUIRE(target->shieldsDown == 1);
    advanceProjectiles(*game, 100);
    CHECK(target->shieldsDown == 2);
}

TEST_CASE_METHOD(Shields, "Fire_Should_LetNextShotThrough_If_BothShieldsWereSpent", "[battle][damage]")
{
    hit(combat::ImpactResult::Intercepted);
    hit(combat::ImpactResult::Intercepted);
    REQUIRE(target->shieldsDown == 2);
    battle->activity.rest();
    CHECK(fire().result == combat::ImpactResult::Penetrated);
}

TEST_CASE_METHOD(Shields, "AdvanceProjectiles_Should_DropAllShields_If_HitByWeapon1026", "[battle][damage]")
{
    gun.key = 1026;
    hit(combat::ImpactResult::Intercepted);
    CHECK(target->shieldsDown == 2);
}

TEST_CASE_METHOD(Shields, "AdvanceProjectiles_Should_OnlyFailTheKustomForceFieldOnAZeroRoll", "[battle][damage]")
{
    const auto counter = GENERATE(0U, 1U);
    CAPTURE(counter);
    titan.shieldType = shield_type::kustomForceField;
    game->random.counter = counter;
    recordEvents();
    hit(combat::ImpactResult::Intercepted);
    CHECK(std::ranges::count(events, Event{battle_event::ShieldHeld{.unitIndex = 1}}) == (counter == 0 ? 0 : 1));
    CHECK(target->shieldsDown == 0);
}

TEST_CASE_METHOD(Shields, "Fire_Should_InterceptTheShotWithoutSpendingTheKustomForceField", "[battle][damage]")
{
    titan.shieldType = shield_type::kustomForceField;
    REQUIRE(fire(1).result == combat::ImpactResult::Intercepted);
    finishVolley();
    CHECK(target->shieldsDown == 0);
    CHECK(target->hitsTaken == 0);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_HitFrontArmour_If_ItHasNoShooter", "[battle][damage]")
{
    constexpr uint8_t front = 100;
    std::ranges::fill(foe.armour, decltype(foe.armour)::value_type{0, 0, front, 0, 0});
    gun.penetration = 1;
    target->position.facing = GENERATE(0, 2, 4, 6);
    recordEvents();
    land(shell).area = 10;
    resolve();
    CHECK(std::ranges::count(events, Event{battle_event::ArmourHit{.unitIndex = 1}}) == 1);
}

TEST_CASE_METHOD(Gunnery, "Fire_Should_UseFrontArmourOnlyWithinOneFacingOfTheAttacker", "[battle][damage]")
{
    const int facing = GENERATE(0, 1, 2, 3, 4, 5, 6, 7);
    CAPTURE(facing);
    target->position.facing = board::standing(facing);
    foe.armour.fill({0, 5, 100, 0, 0});
    const bool front = (facing == 0) || (facing == 1) || (facing == 7);
    CHECK(fire().result == (front ? combat::ImpactResult::Stopped : combat::ImpactResult::Penetrated));
}

TEST_CASE_METHOD(Gunnery, "Fire_Should_SkipTheShootersOwnDeflectorShield", "[battle][damage]")
{
    protect(10);
    protect(11);
    CHECK_FALSE(fire().redirected);
}

TEST_CASE_METHOD(Gunnery, "Fire_Should_SkipAtMostSixShieldedTilesFromTheMuzzle", "[battle][damage]")
{
    const int covered = GENERATE(5, 6, 7);
    CAPTURE(covered);
    target->position.y = 16;
    for (int row = 10; row < 10 + covered; row++)
    {
        protect(row);
    }
    CHECK(fire().redirected == (covered == 7));
}

TEST_CASE_METHOD(Gunnery, "Fire_Should_StopAfterTheFirstPenetrationAgainstASingleVehicle", "[battle][damage]")
{
    foe.flags = unit_type_flag::vehicle;
    type.weaponsInSlot.front() = 3;
    const auto & shot = fire();
    REQUIRE(shot.result == combat::ImpactResult::Penetrated);
    CHECK(shot.hits == 1);
}

TEST_CASE_METHOD(Gunnery, "Fire_Should_DeflectDirectFireAtTheFirstShieldInItsPath", "[battle][damage]")
{
    const auto counter = GENERATE(0U, 8U);
    CAPTURE(counter);
    protect(12);
    const Projectile & shot = fire(counter);
    REQUIRE(shot.redirected == (counter == 0));
    CHECK(shot.tile.y == (counter == 0 ? 12 : 14));
}

TEST_CASE_METHOD(Gunnery, "Fire_Should_NotDeflectShotsAimedAtATitan", "[battle][damage]")
{
    makeTitan();
    protect(12);
    CHECK_FALSE(fire().redirected);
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
        titan.flags |= unit_type_flag::criticalTable;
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

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_StopTheDrive", "[battle][damage]")
{
    roll(1U);
    CHECK((target->disabledWeaponSlotsAndDrive & driveDisabled) != 0U);
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_PreventRepair_If_DriveDamageIsPermanent", "[battle][damage]")
{
    roll(1U | permanent);
    CHECK((target->markedWeaponSlotsAndDrive & driveDisabled) != 0U);
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_DisableListedWeapon", "[battle][damage]")
{
    roll(2U | (3U << 16U));
    CHECK(target->disabledWeaponSlotsAndDrive == (1U << 3U));
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_IgnoreInvalidTitanWeaponSlots", "[battle][damage]")
{
    const auto weaponSlotIndex = GENERATE(255U, 0U, 5U, 6U);
    CAPTURE(weaponSlotIndex);
    roll(2U | (weaponSlotIndex << 16U));
    CHECK(target->disabledWeaponSlotsAndDrive == (weaponSlotIndex < 6 ? 1U << weaponSlotIndex : 0U));
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_DisableBothWeaponSlotsOfTheGutbuster", "[battle][damage]")
{
    gun.key = 1026;
    target->weaponSlots.at(2) = &gun;
    roll(2U | permanent | (2U << 16U));
    CHECK(target->disabledWeaponSlotsAndDrive == 0xcU);
    CHECK(target->markedWeaponSlotsAndDrive == 0xcU);
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_DisableOnlyTheDamagedWeaponSlotOnAnOrdinaryWeapon", "[battle][damage]")
{
    gun.key = 1025;
    target->weaponSlots.at(2) = &gun;
    roll(2U | permanent | (2U << 16U));
    CHECK(target->disabledWeaponSlotsAndDrive == 4U);
    CHECK(target->markedWeaponSlotsAndDrive == 4U);
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_ShowOnlyTheFirstEightDamagedSystems", "[battle][damage]")
{
    const auto system = GENERATE(7U, 8U, 9U);
    const auto kind = GENERATE(1U, 2U);
    CAPTURE(system, kind);
    roll(kind | permanent | (1U << 16U) | (system << 24U));
    CHECK(target->damagedSystems == (system == 7U ? 0x80U : 0U));
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_SlowTheDriveAfterARepairableHullHit", "[battle][damage]")
{
    roll(3U);
    CHECK(target->disabledWeaponSlotsAndDrive == drive_flag::damaged);
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_DestroyATitan_If_ExtraDamageUsesItsLastHit", "[battle][damage]")
{
    target->hitsTaken = 9;
    roll(0U);
    CHECK(destroyed());
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_DestroyTitan_If_ReactorFails", "[battle][damage]")
{
    roll(3U | permanent);
    CHECK(destroyed());
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_ShowDamagedPart_If_WeaponIsLost", "[battle][damage]")
{
    roll(2U | permanent | (3U << 16U) | (2U << 24U));
    CHECK(target->damagedSystems == (1U << 2U));
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_DamageHull_If_TableListsNoPart", "[battle][damage]")
{
    roll(0U);
    CHECK(target->hitsTaken >= 3);
}

TEST_CASE_METHOD(Critical, "AdvanceProjectiles_Should_DoNothingElse_If_TableListsLuckyEscape", "[battle][damage]")
{
    roll(4U);
    CHECK(((target->hitsTaken == 1) && (target->disabledWeaponSlotsAndDrive == 0U)));
}

TEST_CASE_METHOD(Gunnery, "Fire_Should_ReadTheDeflectingTileAsPixelsForAKustomKannon", "[battle][damage]")
{
    struct Aim
    {
        uint32_t flags;
        int row;
        combat::ImpactResult result;
        int x;
        int y;
    };
    const auto aim = GENERATE(Aim{0, 12, combat::ImpactResult::Deflected, 10, 12},
                              Aim{0, 14, combat::ImpactResult::Deflected, 10, 14},
                              Aim{weapon_flag::indirectClass, 12, combat::ImpactResult::Stopped, 320, 465},
                              Aim{weapon_flag::indirectClass, 14, combat::ImpactResult::Deflected, 10, 14});
    CAPTURE(aim.flags, aim.row);
    gun.flags = weapon_flag::effectClass | weapon_flag::kustomKannon | aim.flags;
    foe.armour.fill({0, 5, 100, 100, 100});
    protect(aim.row);
    const auto & shot = fire(1);
    REQUIRE(shot.result == aim.result);
    CHECK(shot.flight.x + shot.flight.dx == aim.x);
    CHECK(shot.flight.y + shot.flight.dy == aim.y);
}
