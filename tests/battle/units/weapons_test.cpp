#include "battle/units/weapons.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("UnitWeapon_Should_ReturnReplacement_If_WeaponSlotIsConfigurable", "[battle][weapons]")
{
    const Weapon replacement{};
    UnitType type{};
    type.count = 1;
    type.weapons.front() = -1;
    const Unit unit{.unitType = &type, .replacement = &replacement};

    CHECK(unitWeapon(&unit, 0) == &replacement);
}

TEST_CASE("UnitWeapon_Should_PreferMountedWeapon_If_UnitIsTitan", "[battle][weapons]")
{
    const Weapon standard{};
    const Weapon mounted{};
    UnitType type{};
    type.count = 1;
    type.weapon.front() = &standard;
    const Unit unit{.unitType = &type, .mounted = {&mounted}, .flags = unit_flag::titan};

    CHECK(unitWeapon(&unit, 0) == &mounted);
}

TEST_CASE("UnitWeapon_Should_IgnoreMount_If_SlotIsPastWeaponCount", "[battle][weapons]")
{
    const Weapon mounted{};
    UnitType type{};
    type.count = 1;
    const Unit unit{.unitType = &type, .mounted = {nullptr, &mounted}, .flags = unit_flag::titan};

    CHECK(unitWeapon(&unit, 1) == nullptr);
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
    weaponBounds(&unit, &maximum, &minimum);
    CHECK(maximum == 12);
    CHECK(minimum == 10);
}
