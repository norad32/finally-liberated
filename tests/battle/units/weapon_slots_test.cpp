#include "fl/battle/unit.hpp"
#include "fl/battle/weapon_slots.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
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
