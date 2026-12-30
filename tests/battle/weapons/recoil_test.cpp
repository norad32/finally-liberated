#include "fl/battle/attack.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("FinishLaunch_Should_KeepAnOrdinaryVehicleActive", "[battle][weapons]")
{
    const UnitType tank{.flags = unit_type_flag::vehicle};
    Unit unit{.unitType = &tank};
    combat::finishLaunch(unit);
    CHECK(unit.isActive());
}

TEST_CASE("FinishLaunch_Should_RetireASpentDeathstrike", "[battle][weapons]")
{
    const UnitType launcher{.key = unit_key::deathstrike, .flags = unit_type_flag::vehicle};
    Unit unit{.unitType = &launcher, .flags = unit_flag::oneShotBankUsed};
    REQUIRE(unit.isActive());
    combat::finishLaunch(unit);
    CHECK_FALSE(unit.isActive());
}

TEST_CASE("FinishLaunch_Should_DisableOnlyTheMissileSlotOnAWarlord", "[battle][weapons]")
{
    const UnitType warlord{.key = unit_key::warlord, .flags = 0x70U, .count = 4};
    Unit titan{.unitType = &warlord, .flags = unit_flag::titan | unit_flag::multipleHits | unit_flag::oneShotBankUsed};
    REQUIRE_FALSE(weaponDisabled(titan, 3));
    combat::finishLaunch(titan);
    CHECK_FALSE(weaponDisabled(titan, 0));
    CHECK_FALSE(weaponDisabled(titan, 1));
    CHECK_FALSE(weaponDisabled(titan, 2));
    CHECK(weaponDisabled(titan, 3));
}

TEST_CASE("FinishLaunch_Should_KeepAWalkerActiveAfterASingleShot", "[battle][weapons]")
{
    const UnitType walker{.flags = 0x40U};
    Unit unit{.unitType = &walker, .flags = unit_flag::multipleHits | unit_flag::oneShotBankUsed};
    combat::finishLaunch(unit);
    CHECK(unit.isActive());
}
