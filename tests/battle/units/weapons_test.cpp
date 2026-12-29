#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_test_macros.hpp>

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
