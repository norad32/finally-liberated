#include "fl/battle/unit.hpp"
#include "fl/battle/weapon_slots.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

// A Warhound Titan with one weapon to choose.
struct OptionalWeapons
{
    static constexpr uint32_t weaponSlot = 0x40000U;
    std::array<Weapon, 3> weapons{
        Weapon{.key = 1003, .flags = weaponSlot},
        Weapon{.key = 1045, .flags = weaponSlot},
        Weapon{.key = 1067, .flags = weaponSlot},
    };
    Catalogue catalogue{.weapons = weapons.data(), .weapon_count = weapons.size()};
    UnitType type{.key = unit_key::warhound, .weapons = {-1}, .flags = unit_type_flag::hasOptionalWeapons, .count = 1};
    Unit titan{.unitType = &type, .flags = unit_flag::titan};
};

} // namespace

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_ReplaceWeapon", "[battle][weapons]")
{
    REQUIRE(setSlotWeapon(&catalogue, titan, 0, 1045));
    CHECK(unitWeapon(titan, 0) == &weapons.at(1));
    CHECK(validWeaponSlots(titan));
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_RejectWeapon_If_ChassisCannotCarryIt", "[battle][weapons]")
{
    CHECK_FALSE(setSlotWeapon(&catalogue, titan, 0, 1003));
    CHECK(unitWeapon(titan, 0) == nullptr);
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_RejectWeapon_If_WeaponSlotIsFixed", "[battle][weapons]")
{
    type.weapons.front() = 1067;
    CHECK_FALSE(setSlotWeapon(&catalogue, titan, 0, 1045));
}

TEST_CASE_METHOD(OptionalWeapons, "ValidWeaponSlots_Should_RejectEmptyWeaponSlot", "[battle][weapons]")
{
    CHECK_FALSE(validWeaponSlots(titan));
}

TEST_CASE_METHOD(OptionalWeapons,
                 "ValidWeaponSlots_Should_RejectWeaponSlot_If_ArtworkBelongsToAnotherWeapon",
                 "[battle][weapons]")
{
    REQUIRE(setSlotWeapon(&catalogue, titan, 0, 1045));
    titan.weaponSlots.front() = &weapons.at(2);
    CHECK_FALSE(validWeaponSlots(titan));
}

TEST_CASE("WeaponSlotOptions_Should_OfferTheLastWarlordMissileSlot", "[battle][weapons]")
{
    const auto * weaponSlot = weaponSlotOptions(unit_key::warlord, 3);
    REQUIRE(weaponSlot);
    CHECK(weaponSlot->initial == 1069);
}

TEST_CASE("WeaponSlotOptions_Should_RejectSlotsOutsideTheChassis", "[battle][weapons]")
{
    const int weaponSlotIndex = GENERATE(-1, 2, 3, 4);
    CAPTURE(weaponSlotIndex);
    CHECK(weaponSlotOptions(unit_key::warhound, weaponSlotIndex) == nullptr);
}

TEST_CASE("WeaponSlotOptions_Should_RejectUnknownChassis", "[battle][weapons]")
{
    CHECK(weaponSlotOptions(0, 0) == nullptr);
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_RejectAnUnknownWeapon", "[battle][weapons]")
{
    CHECK_FALSE(setSlotWeapon(&catalogue, titan, 0, 9999));
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_KeepTheChosenWeapon_If_TheNewSlotIsOutOfBounds", "[battle][weapons]")
{
    const int weaponSlotIndex = GENERATE(-1, 1);
    CAPTURE(weaponSlotIndex);
    REQUIRE(setSlotWeapon(&catalogue, titan, 0, 1045));
    REQUIRE_FALSE(setSlotWeapon(&catalogue, titan, weaponSlotIndex, 1067));
    CHECK(unitWeapon(titan, 0) == &weapons.at(1));
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_RejectReplacementsWithoutOptionalWeapons", "[battle][weapons]")
{
    type.flags = 0;
    CHECK_FALSE(setSlotWeapon(&catalogue, titan, 0, 1045));
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_RejectAnIncompatibleWeaponClass", "[battle][weapons]")
{
    weapons.at(1).flags = 0x20000U;
    CHECK_FALSE(setSlotWeapon(&catalogue, titan, 0, 1045));
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_FitBothWarhoundWeaponsIndependently", "[battle][weapons]")
{
    type.count = 2;
    type.weapons.at(1) = -1;
    REQUIRE(setSlotWeapon(&catalogue, titan, 0, 1045));
    REQUIRE(setSlotWeapon(&catalogue, titan, 1, 1067));
    CHECK(unitWeapon(titan, 0) == &weapons.at(1));
    CHECK(unitWeapon(titan, 1) == &weapons.at(2));
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_SkipTheEmptyFirstSlotOnADeathstrike", "[battle][weapons]")
{
    weapons.front().flags = 0x80000U;
    const UnitType launcher{
        .key = unit_key::deathstrike,
        .weapons = {-2, -1},
        .flags = unit_type_flag::vehicle | unit_type_flag::hasOptionalWeapons,
        .count = 2,
    };
    Unit unit{.unitType = &launcher};
    REQUIRE(setSlotWeapon(&catalogue, unit, 1, 1003));
    CHECK(unitWeapon(unit, 1) == &weapons.front());
}

TEST_CASE_METHOD(OptionalWeapons, "ValidWeaponSlots_Should_RejectAnUnexpectedQuantity", "[battle][weapons]")
{
    REQUIRE(setSlotWeapon(&catalogue, titan, 0, 1045));
    titan.quantity.front() = 2;
    CHECK_FALSE(validWeaponSlots(titan));
}

TEST_CASE_METHOD(OptionalWeapons, "ValidWeaponSlots_Should_RejectAChangedFixedWeapon", "[battle][weapons]")
{
    type.weapons.front() = 1045;
    type.weapon.front() = &weapons.at(1);
    titan.weaponSlots.front() = &weapons.at(1);
    REQUIRE(validWeaponSlots(titan));
    titan.weaponSlots.front() = &weapons.at(2);
    CHECK_FALSE(validWeaponSlots(titan));
}

TEST_CASE_METHOD(OptionalWeapons, "ValidWeaponSlots_Should_RejectAnIncompatibleWeapon", "[battle][weapons]")
{
    titan.weaponSlots.front() = &weapons.front();
    CHECK_FALSE(validWeaponSlots(titan));
}

TEST_CASE_METHOD(OptionalWeapons, "SetSlotWeapon_Should_RejectAThirdOptionalWeaponOnAWarhound", "[battle][weapons]")
{
    type.count = 3;
    type.weapons = {-1, -1, -1};
    CHECK_FALSE(setSlotWeapon(&catalogue, titan, 2, 1045));
}

TEST_CASE_METHOD(OptionalWeapons,
                 "ValidWeaponSlots_Should_RejectAMissileStoredAsATitanWeaponOnADeathstrike",
                 "[battle][weapons]")
{
    type.key = unit_key::deathstrike;
    type.flags |= unit_type_flag::vehicle;
    weapons.front().flags = 0x80000U;
    const Unit launcher{.unitType = &type, .weaponSlots = {&weapons.front()}};
    CHECK_FALSE(validWeaponSlots(launcher));
}
