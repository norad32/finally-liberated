#include "fl/battle/formation.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <utility>

namespace
{

UnitType chassis(UnitClass unitClass)
{
    return {.flags = static_cast<uint32_t>(std::to_underlying(unitClass)) << 4U};
}

} // namespace

TEST_CASE("MakeSquad_Should_FillEveryInfantryPosition", "[battle][formation]")
{
    const UnitType infantry = chassis(UnitClass::Infantry);
    Unit unit{.unitType = &infantry};
    const auto seed = GENERATE(0U, 1U, 2U, 3U);
    CAPTURE(seed);
    Random random{.state = seed};
    makeSquad(unit, CosmeticRandom{random});
    for (int squadMember = 0; squadMember < board::squadMembers; squadMember++)
    {
        CAPTURE(squadMember);
        CHECK(unit.isAlive(squadMember));
    }
}

TEST_CASE("MakeSquad_Should_AssignTheShortestDelayToTheSquadLeader", "[battle][formation]")
{
    const UnitType infantry = chassis(UnitClass::Infantry);
    Unit unit{.unitType = &infantry};
    const auto seed = GENERATE(0U, 1U, 2U, 3U, 4U, 5U);
    CAPTURE(seed);
    Random random{.state = seed};
    makeSquad(unit, CosmeticRandom{random});
    REQUIRE(unit.isAlive(board::squadLeader));
    for (const auto delay : unit.squadMemberDelays)
    {
        CHECK(unit.squadMemberDelays.at(board::squadLeader) <= delay);
    }
}

TEST_CASE("MakeSquad_Should_PairTheFirstSquadMemberWithTheSquadLeader_If_Mounted", "[battle][formation]")
{
    const auto unitClass = GENERATE(UnitClass::Cavalry, UnitClass::Bike);
    CAPTURE(unitClass);
    const UnitType mounted = chassis(unitClass);
    Unit unit{.unitType = &mounted};
    Random random{};
    makeSquad(unit, CosmeticRandom{random});
    CHECK(unit.isAlive(0));
    CHECK_FALSE(unit.isAlive(1));
    CHECK_FALSE(unit.isAlive(2));
    CHECK_FALSE(unit.isAlive(3));
    CHECK(unit.isAlive(board::squadLeader));
}

TEST_CASE("EquipUnit_Should_RecogniseAFlyer", "[battle][formation]")
{
    const UnitType flyer = chassis(UnitClass::Flyer);
    Unit unit{.unitType = &flyer};
    Random random{};
    equipUnit(unit, Dice{random});
    CHECK(unit.isFlyer());
}

TEST_CASE("EquipUnit_Should_GiveShieldedUnitsTheirFullShieldAllowance", "[battle][formation]")
{
    const auto unitClass = GENERATE(UnitClass::Walker, UnitClass::SuperHeavy, UnitClass::Titan);
    CAPTURE(unitClass);
    UnitType type = chassis(unitClass);
    type.shields = 3;
    Unit unit{.unitType = &type};
    Random random{};
    equipUnit(unit, Dice{random});
    CHECK(unit.shields == 3);
}

TEST_CASE("EquipUnit_Should_AddOneDieToTheBaseNumberOfPowerFields", "[battle][formation]")
{
    struct Roll
    {
        uint32_t counter;
        int shields;
    };

    const auto unitClass = GENERATE(UnitClass::SuperHeavy, UnitClass::Titan);
    const auto roll = GENERATE(Roll{0, 3}, Roll{3, 8});
    CAPTURE(unitClass, roll.counter);
    UnitType type = chassis(unitClass);
    type.shields = 0xfe;
    Unit unit{.unitType = &type};
    Random random{.counter = roll.counter};
    equipUnit(unit, Dice{random});
    CHECK(unit.shields == roll.shields);
}

TEST_CASE("EquipUnit_Should_KeepTheChosenTitanWeaponBesideAFixedWeapon", "[battle][formation]")
{
    const Weapon chosen{};
    const Weapon fixed{};
    UnitType type = chassis(UnitClass::Titan);
    type.count = 2;
    type.weapons = {-1, 1003};
    type.weapon.at(1) = &fixed;
    Unit unit{.unitType = &type, .weaponSlots = {&chosen}};
    Random random{};
    equipUnit(unit, Dice{random});
    CHECK(unitWeapon(unit, 0) == &chosen);
    CHECK(unitWeapon(unit, 1) == &fixed);
}
