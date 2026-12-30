#include "fl/battle/battlefield.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

struct ArmySelection
{
    std::unique_ptr<Battlefield> battlefield = std::make_unique<Battlefield>();
    UnitType bomber{.cost = 40, .flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};
    UnitType transport{.cost = 50, .flags = unit_type_flag::flyer};
    UnitType tank{.cost = 210, .flags = unit_type_flag::vehicle};
    DetachmentCard bombers{.count = 3, .unitTypes = {&bomber, &bomber, &bomber}};
    DetachmentCard gunship{.count = 1, .unitTypes = {&transport}};
    DetachmentCard armour{.count = 1, .unitTypes = {&tank}};

    ArmySelection() { battlefield->scenario = 0x4200; }
};

} // namespace

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_RejectStrikeCraftAlone", "[battle][deployment]")
{
    CHECK(checkArmy(*battlefield, 0, std::array{&bombers}) == ArmyComposition::StrikeCraftOnly);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_AcceptAFlyerThatDeploysOnTheMap", "[battle][deployment]")
{
    CHECK(checkArmy(*battlefield, 0, std::array{&gunship}) == ArmyComposition::Ready);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_RejectALoneTank_If_DefendingInRelief", "[battle][deployment]")
{
    CHECK(checkArmy(*battlefield, 1, std::array{&armour}) == ArmyComposition::TooLargeForRelief);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_AcceptALoneTank_If_AttackingInRelief", "[battle][deployment]")
{
    CHECK(checkArmy(*battlefield, 0, std::array{&armour}) == ArmyComposition::Ready);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_AcceptALoneTank_If_DefendingInAssault", "[battle][deployment]")
{
    battlefield->scenario = 0x2200;
    CHECK(checkArmy(*battlefield, 1, std::array{&armour}) == ArmyComposition::Ready);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_CountEachUnitInADetachmentTowardsRelief", "[battle][deployment]")
{
    CHECK(checkArmy(*battlefield, 1, std::array{&armour, &bombers}) == ArmyComposition::Ready);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_AcceptAQuarterOfTheArmyInOneUnitForRelief", "[battle][deployment]")
{
    tank.cost = 150;
    CHECK(checkArmy(*battlefield, 1, std::array{&armour, &gunship}) == ArmyComposition::Ready);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_RejectTooFewResourcePointsInSmallUnitsForRelief", "[battle][deployment]")
{
    CHECK(checkArmy(*battlefield, 1, std::array{&armour, &armour, &gunship}) == ArmyComposition::TooLargeForRelief);
}
