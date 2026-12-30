#include "fl/battle/allowance.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <optional>

namespace
{

struct ArmedVehicle
{
    Weapon gun{};
    UnitType vehicle{.flags = 0x60U, .halfMovementRate = 5, .count = 1, .weapon = {&gun}};
    Unit unit{.unitType = &vehicle, .flags = unit_flag::multipleHits};
};

} // namespace

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_RestoreMovementPointsAtTheStartOfATurn", "[battle][unit]")
{
    const int turn = GENERATE(1, 2);
    CAPTURE(turn);
    unit.movementPoints = 0;
    refreshAllowance(unit, turn, std::nullopt);
    CHECK(unit.movementPoints == 10);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_HalveMovementPoints_If_DriveIsDamaged", "[battle][unit]")
{
    unit.disabledWeaponSlotsAndDrive = drive_flag::damaged;
    refreshAllowance(unit, 2, std::nullopt);
    CHECK(unit.movementPoints == 5);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_PreventMovement_If_DriveIsDestroyed", "[battle][unit]")
{
    unit.disabledWeaponSlotsAndDrive = drive_flag::destroyed;
    refreshAllowance(unit, 2, std::nullopt);
    CHECK(unit.movementPoints == 0);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_AddOneDieToVariableMovement", "[battle][unit]")
{
    struct Roll
    {
        uint32_t counter;
        int movementPoints;
    };

    const auto roll = GENERATE(Roll{0, 11}, Roll{3, 16});
    CAPTURE(roll.counter);
    Random random{.counter = roll.counter};
    vehicle.flags |= unit_type_flag::variableMovementRate;
    refreshAllowance(unit, 2, Dice{random});
    CHECK(unit.movementPoints == roll.movementPoints);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_UseBaseMovement_If_NoDieIsAvailable", "[battle][unit]")
{
    vehicle.flags |= unit_type_flag::variableMovementRate;
    refreshAllowance(unit, 2, std::nullopt);
    CHECK(unit.movementPoints == 10);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_RestoreTwoShotsForAnOrdinaryWeapon", "[battle][unit]")
{
    const int turn = GENERATE(1, 2);
    CAPTURE(turn);
    refreshAllowance(unit, turn, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::primary) == 2);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_GrantSnapFireOnTheFirstTurn", "[battle][unit]")
{
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(weapon_bank::value(unit.snapFireShots, weapon_bank::primary) == 1);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_KeepADisabledWeaponSilent", "[battle][unit]")
{
    unit.disabledWeaponSlotsAndDrive = 1;
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(unit.shotsRemaining == 0);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_LimitShots_If_DriveIsDamaged", "[battle][unit]")
{
    unit.disabledWeaponSlotsAndDrive = drive_flag::damaged;
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::primary) == 1);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_GiveStrikeCraftOneShot", "[battle][unit]")
{
    vehicle.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft;
    unit.flags = unit_flag::flyer;
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::primary) == 1);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_GiveBarrageWeaponsOneShot", "[battle][unit]")
{
    gun.flags = weapon_flag::indirectClass;
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::primary) == 1);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_KeepBothShotsForSpecialIndirectWeapons", "[battle][unit]")
{
    gun.flags = weapon_flag::indirectClass | weapon_flag::specialClass | 1U;
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::primary) == 2);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_KeepTheOneShotWeaponBankSeparate", "[battle][unit]")
{
    vehicle.count = 2;
    vehicle.lastBankStarts.front() = 1;
    vehicle.weapon.at(1) = &gun;
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::oneShot) == 1);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_StartReloadingWeaponsReady", "[battle][unit]")
{
    gun.flags = weapon_flag::reloads;
    refreshAllowance(unit, 1, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::primary) == 2);
}

TEST_CASE_METHOD(ArmedVehicle, "RefreshAllowance_Should_RequireAFullTurnToReload", "[battle][unit]")
{
    gun.flags = weapon_flag::reloads;
    refreshAllowance(unit, 2, std::nullopt);
    REQUIRE(unit.shotsRemaining == 0);
    refreshAllowance(unit, 3, std::nullopt);
    CHECK(weapon_bank::value(unit.shotsRemaining, weapon_bank::primary) == 2);
}
