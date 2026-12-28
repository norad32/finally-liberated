#include "fl/battle/mounts.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

namespace
{

// A Warhound Titan with one weapon to choose.
struct Loadout
{
    static constexpr uint32_t gunMount = 0x40000U;
    std::array<Weapon, 3> weapons{
        Weapon{.key = 1003, .flags = gunMount},
        Weapon{.key = 1045, .flags = gunMount},
        Weapon{.key = 1067, .flags = gunMount},
    };
    Catalogue catalogue{.weapons = weapons.data(), .weapon_count = weapons.size()};
    UnitType type{.key = unit_key::warhound, .weapons = {-1}, .flags = unit_type_flag::configurable, .count = 1};
    Unit titan{.unitType = &type, .flags = unit_flag::titan};
};

} // namespace

TEST_CASE_METHOD(Loadout, "MountWeapon_Should_ReplaceWeapon", "[battle][weapons]")
{
    REQUIRE(mountWeapon(&catalogue, titan, 0, 1045));
    CHECK(unitWeapon(titan, 0) == &weapons.at(1));
    CHECK(validMounts(titan));
}

TEST_CASE_METHOD(Loadout, "MountWeapon_Should_RejectWeapon_If_ChassisCannotCarryIt", "[battle][weapons]")
{
    CHECK_FALSE(mountWeapon(&catalogue, titan, 0, 1003));
    CHECK(unitWeapon(titan, 0) == nullptr);
}

TEST_CASE_METHOD(Loadout, "MountWeapon_Should_RejectWeapon_If_SlotIsFixed", "[battle][weapons]")
{
    type.weapons.front() = 1067;
    CHECK_FALSE(mountWeapon(&catalogue, titan, 0, 1045));
}

TEST_CASE_METHOD(Loadout, "ValidMounts_Should_RejectEmptyMount", "[battle][weapons]")
{
    CHECK_FALSE(validMounts(titan));
}

TEST_CASE_METHOD(Loadout, "ValidMounts_Should_RejectMount_If_ArtworkBelongsToAnotherWeapon", "[battle][weapons]")
{
    REQUIRE(mountWeapon(&catalogue, titan, 0, 1045));
    titan.mounted.front() = &weapons.at(2);
    CHECK_FALSE(validMounts(titan));
}
