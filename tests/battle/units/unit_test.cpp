#include "fl/battle/limits.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <utility>

namespace
{

UnitType ofClass(UnitClass unitClass)
{
    return {.flags = static_cast<uint32_t>(std::to_underlying(unitClass)) << 4U};
}

struct Walkers
{
    Unit unit;

    Walkers() { unit.squadMemberDelays.fill(1); }
};

} // namespace

TEST_CASE("UnitType_Should_NameItsClass", "[battle][unit]")
{
    CHECK(ofClass(UnitClass::Titan).unitClass() == UnitClass::Titan);
    CHECK(UnitType{.flags = unit_type_flag::vehicle | unit_type_flag::wide}.unitClass() == UnitClass::Vehicle);
    CHECK(UnitType{.flags = unit_type_flag::vehicle | unit_type_flag::wide}.isWide());
}

TEST_CASE("SquadSize_Should_DependOnClass", "[battle][unit]")
{
    const auto size = [](UnitClass unitClass)
    {
        const UnitType type = ofClass(unitClass);
        return squadSize(type);
    };
    CHECK(size(UnitClass::Infantry) == board::squadMembers);
    CHECK(size(UnitClass::Cavalry) == 2);
    CHECK(size(UnitClass::Bike) == 2);
    CHECK(size(UnitClass::Walker) == 1);
    CHECK(size(UnitClass::Vehicle) == 1);
    CHECK(size(UnitClass::Aircraft) == 1);
}

TEST_CASE_METHOD(Walkers, "IsWalking_Should_IncludeSquadLeader", "[battle][unit]")
{
    CHECK_FALSE(unit.isWalking());
    unit.squadMembers.at(board::squadLeader).walking = true;
    CHECK(unit.isWalking());
    CHECK_FALSE(unit.areSquadMembersWalking());
}

TEST_CASE_METHOD(Walkers, "AreSquadMembersWalking_Should_IgnoreDeadSquadMembers", "[battle][unit]")
{
    unit.squadMembers.front().walking = true;
    CHECK(unit.areSquadMembersWalking());
    unit.squadMemberDelays.front() = 0;
    CHECK_FALSE(unit.areSquadMembersWalking());
}

TEST_CASE("IsActive_Should_BeFalse_If_AboardOrDestroyed", "[battle][unit]")
{
    CHECK(Unit{}.isActive());
    CHECK_FALSE(Unit{.flags = unit_flag::embarked}.isActive());
    CHECK_FALSE(Unit{.flags = unit_flag::destroyed}.isActive());
    CHECK(Unit{.flags = unit_flag::destroyed}.isDestroyed());
}
