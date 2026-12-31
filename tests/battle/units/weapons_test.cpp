#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

TEST_CASE("UnitWeapon_Should_ReturnReplacement_If_WeaponSlotIsConfigurable", "[battle][weapons]")
{
    const Weapon replacement{};
    UnitType type{};
    type.count = 1;
    type.weapons.front() = -1;
    const Unit unit{.unitType = &type, .replacement = &replacement};

    CHECK(unitWeapon(unit, 0) == &replacement);
}

TEST_CASE("UnitWeapon_Should_PreferSlotWeapon_If_UnitIsTitan", "[battle][weapons]")
{
    const Weapon standard{};
    const Weapon slotWeapon{};
    UnitType type{};
    type.count = 1;
    type.weapon.front() = &standard;
    const Unit unit{.unitType = &type, .weaponSlots = {&slotWeapon}, .flags = unit_flag::titan};

    CHECK(unitWeapon(unit, 0) == &slotWeapon);
}

TEST_CASE("UnitWeapon_Should_IgnoreWeaponSlot_If_WeaponSlotIsPastWeaponCount", "[battle][weapons]")
{
    const Weapon slotWeapon{};
    UnitType type{};
    type.count = 1;
    const Unit unit{.unitType = &type, .weaponSlots = {nullptr, &slotWeapon}, .flags = unit_flag::titan};

    CHECK(unitWeapon(unit, 1) == nullptr);
}

TEST_CASE("WeaponBounds_Should_LimitRangeToTwelveTiles", "[battle][weapons]")
{
    const Weapon gun{.flags = weapon_flag::minimumRange, .range = 40};
    UnitType type{};
    type.count = 1;
    type.weapon.front() = &gun;
    const Unit unit{.unitType = &type};
    int maximum{};
    int minimum{};
    weaponBounds(unit, &maximum, &minimum);
    CHECK(maximum == 12);
    CHECK(minimum == 10);
}

TEST_CASE("UnitWeapon_Should_RejectNegativeSlotNumbers", "[battle][weapons]")
{
    const Weapon gun{};
    const UnitType type{.count = 1, .weapon = {&gun}};
    CHECK(unitWeapon(Unit{.unitType = &type}, -1) == nullptr);
}

TEST_CASE("WeaponBounds_Should_IgnoreDisabledWeapons", "[battle][weapons]")
{
    const Weapon gun{.range = 8};
    const Weapon launcher{.flags = weapon_flag::minimumRange, .range = 32};
    const UnitType type{.count = 2, .weapon = {&launcher, &gun}};
    const Unit unit{.unitType = &type, .disabledWeaponSlotsAndDrive = 1, .flags = unit_flag::multipleHits};
    int maximum{};
    int minimum{};
    weaponBounds(unit, &maximum, &minimum);
    CHECK(maximum == 8);
    CHECK(minimum == 0);
}

TEST_CASE("WeaponBounds_Should_StopAtAnEmptySlot", "[battle][weapons]")
{
    const Weapon gun{.range = 10};
    const UnitType type{.weapons = {-2, 1003}, .count = 2, .weapon = {nullptr, &gun}};
    int maximum{};
    int minimum{};
    weaponBounds(Unit{.unitType = &type}, &maximum, &minimum);
    CHECK(maximum == 0);
}

namespace
{

struct WeaponBanks
{
    Weapon cannon{.range = 8};
    Weapon launcher{.flags = weapon_flag::indirect | weapon_flag::minimumRange, .range = 31};
    Weapon missile{.flags = weapon_flag::antiAir, .range = 42};
    Weapon rocket{.key = weapon_key::pulsaRokkit, .flags = weapon_flag::specialClass | weapon_flag::minimumRange, .range = 36};
    UnitType type{.split = 1, .lastBankStarts = {2, 3}, .count = 4, .weapon = {&cannon, &launcher, &missile, &rocket}};
    Unit unit{.unitType = &type, .shotsRemaining = 0x1122};
};

} // namespace

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_RejectOutOfRangeBanks", "[battle][weapons]")
{
    const int bank = GENERATE(-1, 4);
    CAPTURE(bank);
    CHECK(weaponBank(unit, bank).end == -1);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_KeepThePulsaMinimum_If_TheSpecialClassIsAbsent", "[battle][weapons]")
{
    rocket.flags = weapon_flag::minimumRange | weapon_flag::indirect;
    rocket.range = 23;
    CHECK(weaponBank(unit, weapon_bank::tertiary).minimum == 12);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_ReportNoBank_If_AllShotsAreSpent", "[battle][weapons]")
{
    unit.shotsRemaining = 0;
    CHECK(weaponBank(unit, weapon_bank::primary).end == -1);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_WrapToTheFirstBankWithShots", "[battle][weapons]")
{
    unit.shotsRemaining = 0x10;
    CHECK(weaponBank(unit, weapon_bank::tertiary).bank == weapon_bank::secondary);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_KeepTheRangesOfFourBanksSeparate", "[battle][weapons]")
{
    struct Example
    {
        int bank;
        int minimum;
        int maximum;
    };
    const auto example = GENERATE(Example{0, 0, 8}, Example{1, 7, 31}, Example{2, 0, 42}, Example{3, 12, 36});
    CAPTURE(example.bank);
    const auto bank = weaponBank(unit, example.bank);
    CHECK(bank.minimum == example.minimum);
    CHECK(bank.maximum == example.maximum);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_EndTheSecondaryBankAtTheNextAvailableBank", "[battle][weapons]")
{
    struct Example
    {
        int16_t oneShot;
        int16_t tertiary;
        int end;
    };
    const auto example = GENERATE(Example{2, 3, 2}, Example{0, 3, 3}, Example{0, 0, 4});
    CAPTURE(example.oneShot, example.tertiary);
    type.lastBankStarts = {example.oneShot, example.tertiary};
    CHECK(weaponBank(unit, weapon_bank::secondary).end == example.end);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_UseTheSecondLauncher_If_TheFirstHasFired", "[battle][weapons]")
{
    type.lastBankStarts = {2, 0};
    unit.flags = unit_flag::alternateWeaponSlot;
    const auto bank = weaponBank(unit, weapon_bank::oneShot);
    CHECK(bank.first == 3);
    CHECK(bank.maximum == 36);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_RejectAnAbsentSecondaryBank", "[battle][weapons]")
{
    type.split = 0;
    CHECK(weaponBank(unit, weapon_bank::secondary).end == -1);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_RejectASecondaryBankWithoutSlots", "[battle][weapons]")
{
    type.split = 2;
    CHECK(weaponBank(unit, weapon_bank::secondary).end == -1);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_RejectAnAlternateLauncherBeyondTheLastSlot", "[battle][weapons]")
{
    type.lastBankStarts = {3, 0};
    unit.flags = unit_flag::alternateWeaponSlot;
    CHECK(weaponBank(unit, weapon_bank::oneShot).end == -1);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_AllowIndirectFire_If_OneWeaponCanFireIndirectly", "[battle][weapons]")
{
    type.split = 2;
    CHECK(weaponBank(unit, weapon_bank::primary).indirect);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_AllowAntiAirFire_If_TheMissileIsAvailable", "[battle][weapons]")
{
    CHECK(weaponBank(unit, weapon_bank::oneShot).antiAir);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_IgnoreDisabledLaunchers", "[battle][weapons]")
{
    type.split = 2;
    unit.flags = unit_flag::multipleHits;
    unit.disabledWeaponSlotsAndDrive = 2;
    CHECK_FALSE(weaponBank(unit, weapon_bank::primary).indirect);
}

TEST_CASE_METHOD(WeaponBanks, "WeaponBank_Should_StopAtAnUnfilledWeaponSlot", "[battle][weapons]")
{
    type.split = 2;
    type.weapons.front() = -1;
    CHECK(weaponBank(unit, weapon_bank::primary).maximum == 0);
}
