#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/regiment_record.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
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

struct Reinforcements : ArmySelection
{
    BattleGame game{.battlefield = *battlefield};
    UnitType infantry{.cost = 30, .flags = unit_type_flag::infantry};
    UnitType heavy{.cost = 300, .flags = unit_type_flag::vehicle | unit_type_flag::wide};
    DetachmentCard mixed{.count = 3, .unitTypes = {&infantry, &tank, &heavy}};
    Regiment::Strip positions{
        {
            {.x = 8, .y = 10, .facing = 4},
            {.x = 12, .y = 9, .facing = 6},
            {.x = 0, .y = -2, .facing = 0},
        },
    };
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

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_RequireFifteenPercentInTheReliefCentre", "[battle][deployment]")
{
    struct Example
    {
        int16_t centre;
        int16_t edge;
        ArmyComposition result;
    };
    const auto example = GENERATE(Example{29, 171, ArmyComposition::TooLargeForRelief},
                                  Example{30, 170, ArmyComposition::Ready},
                                  Example{31, 169, ArmyComposition::Ready});
    CAPTURE(example.centre);
    transport.cost = example.centre;
    tank.cost = example.edge;
    CHECK(checkArmy(*battlefield, 1, std::array{&gunship, &armour}) == example.result);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_RejectAUnitOverTheReliefCentreLimit", "[battle][deployment]")
{
    tank.cost = 149;
    transport.cost = 51;
    CHECK(checkArmy(*battlefield, 1, std::array{&gunship, &armour}) == ArmyComposition::TooLargeForRelief);
}

TEST_CASE_METHOD(ArmySelection, "CheckArmy_Should_IgnoreEmptyDetachmentSlots", "[battle][deployment]")
{
    const std::array<const DetachmentCard *, 3> cards{nullptr, &armour, nullptr};
    CHECK(checkArmy(*battlefield, 0, cards) == ArmyComposition::Ready);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_LeaveRoomForLargeVehiclesInFormation", "[battle][deployment]")
{
    addDetachment(game, 0, mixed, 0, nullptr);
    REQUIRE(battlefield->count == 3);
    CHECK(battlefield->units.front().formationX == 0);
    CHECK(battlefield->units.at(1).formationX == 2);
    CHECK(battlefield->units.at(2).formationX == 6);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_FormASquadForInfantry", "[battle][deployment]")
{
    addDetachment(game, 0, mixed, 0, nullptr);
    REQUIRE(battlefield->count == 3);
    CHECK(battlefield->units.front().isSquad());
    CHECK_FALSE(battlefield->units.at(1).isSquad());
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_KeepTheSurvivingUnitsInCardOrder", "[battle][deployment]")
{
    battlefield->campaignRegimentCount = 1;
    battlefield->armies.front().roster.live.front() = regiment_record::unitBit(0) | regiment_record::unitBit(2);
    addDetachment(game, 0, mixed, 0, nullptr);
    REQUIRE(battlefield->count == 2);
    CHECK(battlefield->units.front().unitType == &infantry);
    CHECK(battlefield->units.at(1).unitType == &heavy);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_OnlyCreditSurvivorsTowardsMorale", "[battle][deployment]")
{
    battlefield->campaignRegimentCount = 1;
    auto & army = battlefield->armies.front();
    army.roster.live.front() = regiment_record::unitBit(1);
    army.moraleScore = 100;
    addDetachment(game, 0, mixed, 0, nullptr);
    CHECK(army.moraleScore == 310);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_CountAllMissingUnitsInAnEmptyDetachment", "[battle][deployment]")
{
    battlefield->campaignRegimentCount = 1;
    addDetachment(game, 0, mixed, 0, nullptr);
    CHECK(battlefield->armies.front().missingUnits.front() == 3);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_PreserveRelativePositionsFromTheRegion", "[battle][deployment]")
{
    addDetachment(game, 1, mixed, 0, &positions);
    REQUIRE(battlefield->count == 3);
    const auto & unit = battlefield->units.at(1);
    CHECK(unit.formationX == 4);
    CHECK(unit.formationY == -1);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_UseTheAnchorFacing_If_TheRegionalStripIsShort", "[battle][deployment]")
{
    addDetachment(game, 1, mixed, 0, &positions);
    REQUIRE(battlefield->count == 3);
    CHECK(battlefield->units.at(2).position.facing == 4);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_ParkStrikeCraftOffTheMap", "[battle][deployment]")
{
    addDetachment(game, 1, bombers, 0, &positions);
    REQUIRE(battlefield->count == 3);
    const auto & unit = battlefield->units.front();
    CHECK(unit.position.x == 0);
    CHECK(unit.position.y == -2);
    CHECK_FALSE(unit.isActive());
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_KeepStrikeCraftClearOfHighGround", "[battle][deployment]")
{
    struct Example
    {
        uint8_t ground;
        int altitude;
    };
    const auto example = GENERATE(Example{208, 256}, Example{224, 256}, Example{240, 272});
    CAPTURE(example.ground);
    auto & map = battlefield->map;
    map.width = 6;
    map.height = 12;
    map.tiles.allocate(72);
    Tile * tile = mapTile(map, 0, -2);
    REQUIRE(tile);
    tile->feature = example.ground;
    addDetachment(game, 0, bombers, 0, nullptr);
    REQUIRE(battlefield->count == 3);
    CHECK(battlefield->units.front().altitude == example.altitude);
}

TEST_CASE_METHOD(Reinforcements, "AddDetachment_Should_LeaveTransportFlyersAvailableForDeployment", "[battle][deployment]")
{
    addDetachment(game, 0, gunship, 0, nullptr);
    REQUIRE(battlefield->count == 1);
    CHECK(battlefield->units.front().isActive());
}
