#include "fl/io/catalog.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("FindWeapon_Should_ReturnFirstRecord_If_KeysAreDuplicated", "[io][catalog]")
{
    std::array<Weapon, 3> records{};
    records.at(0).key = 1;
    records.at(1).key = 42;
    records.at(2).key = 42;
    Catalog catalog{};
    catalog.weapons = records.data();
    catalog.weapon_count = records.size();

    CHECK(findWeapon(&catalog, 42) == &records.at(1));
}

TEST_CASE("FindWeapon_Should_IgnoreRecordsBeyondCatalogCount", "[io][catalog]")
{
    std::array<Weapon, 2> records{};
    records.at(0).key = 1;
    records.at(1).key = 42;
    Catalog catalog{};
    catalog.weapons = records.data();
    catalog.weapon_count = 1;

    CHECK(findWeapon(&catalog, 42) == nullptr);
}

TEST_CASE("FindWeapon_Should_RejectKey_If_NarrowingWouldAliasAnExistingWeapon", "[io][catalog]")
{
    Weapon weapon{};
    weapon.key = 1;
    Catalog catalog{};
    catalog.weapons = &weapon;
    catalog.weapon_count = 1;

    CHECK(findWeapon(&catalog, 65537) == nullptr);
}
