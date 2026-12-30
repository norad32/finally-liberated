#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/save_game.hpp"
#include "support/battle_save.hpp"
#include "support/campaign_battle.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct CampaignFlight : test_support::CampaignBattle
{
    static void replaceEnemyWithFlyer(save_io::SaveGame & saved)
    {
        auto & enemy = saved.campaign->regions.at(target).enemies.front();
        enemy.companies.front().detachments.front().card = 124;
        auto & detachment = detachmentOf(*saved.battle, 1);
        detachment.detachment.card = 124;
        detachment.detachment.unitTypes.front() = 2;
        detachment.detachment.flags |= detachment_flag::parked;
        auto & strikeCraft = detachment.units.front();
        strikeCraft.unit.flags |= unit_flag::flyer | unit_flag::strikeCraft;
        strikeCraft.unit.movementPoints = 0;
        strikeCraft.flyer.emplace().altitude = board::cruiseAltitude;
    }

    static void parkEnemyFlyer(save_io::SaveGame & saved)
    {
        replaceEnemyWithFlyer(saved);
        auto & unit = unitOf(*saved.battle, 1).unit;
        unit.flags |= unit_flag::destroyed;
        unit.x = unit.goalX = 0;
        unit.y = unit.goalY = -2;
        unit.frame = board::standing(2);
    }
};

struct SavedFlight : test_support::EditedBattle
{
    SavedFlight() { addActiveAirStrike(); }

    static save_io::SavedUnit & savedFlyer(save_io::SavedBattle & battle)
    {
        return battle.players.front().companies.front().detachments.back().units.front();
    }
};

struct FlyerSave : test_support::BattleSave
{
    static constexpr unsigned strikeCraftFlag = 0x400000U;
    UnitType type{.key = 101, .flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};
    const DetachmentCard card{.key = 123, .count = 1, .unitTypes = {&type}};
    Unit & flyer = game->session.units.front();

    FlyerSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 1;
        session.count = 1;
        flyer.unitType = &type;
        flyer.armyIndex = 1;
        flyer.flags = unit_flag::flyer | strikeCraftFlag | unit_flag::destroyed;
        flyer.position = {.x = 0, .y = -2, .facing = 17};
        flyer.route.goal = flyer.position;
        flyer.altitude = 272;
    }

    void launch()
    {
        flyer.flags &= ~unit_flag::destroyed;
        flyer.position = {.x = 68, .y = 48, .facing = 22};
        flyer.route.goal = flyer.position;
        flyer.altitude = 256;
        game->session.battle->airStrikeUnit = &flyer;
        game->session.battle->noSelection = false;
        game->session.battle->airStrikeUsed = true;
    }

    [[nodiscard]] std::string savedFlyer() const
    {
        REQUIRE(store());
        // The 56-byte unit and altitude precede the selection and two empty lists.
        const auto data = read("0.dat");
        REQUIRE(data.size() >= 60 + 24);
        return data.substr(data.size() - 60 - 24, 60);
    }
};

} // namespace

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_KeepParkedAltitudeAboveCruise", "[io][save][flyer]")
{
    CHECK(savedFlyer().ends_with("\x10\x01\0\0"sv));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_WriteCruiseAltitude_If_AirStrikeIsActive", "[io][save][flyer]")
{
    launch();
    CHECK(savedFlyer().ends_with("\0\x01\0\0"sv));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_SaveReturnPoseIndependentlyOfFacing", "[io][save][flyer]")
{
    flyer.altitude = 256;
    flyer.recallFrame = 18;
    CHECK(savedFlyer().substr(48, 2) == "\x12\0"sv);
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_RejectParkedFlyer_If_OnMap", "[io][save][flyer]")
{
    flyer.position.y = 0;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_RejectFlyer_If_StrikeCraftFlagIsMissing", "[io][save][flyer]")
{
    flyer.flags &= ~strikeCraftFlag;
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_KeepAltitudeOfLandSpeeder", "[io][save][flyer]")
{
    type.flags = unit_type_flag::flyer;
    flyer.flags = unit_flag::flyer;
    flyer.position = {.x = 68, .y = 48, .facing = 22};
    flyer.route.goal = flyer.position;
    flyer.altitude = 32;
    REQUIRE(isAllowed());
    CHECK(savedFlyer().ends_with("\x20\0\0\0"sv));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_PreserveAutosave_If_FlyerIsNotTheAirStrikeUnit", "[io][save][flyer]")
{
    write("0.dat", "previous");
    launch();
    game->session.battle->airStrikeUnit = nullptr;
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_RejectParkedFlyerOutsideFirstColumn", "[io][save][flyer]")
{
    flyer.position.x = 1;
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_AllowStrikeInOpeningBattle", "[io][save][flyer]")
{
    game->session.flags = session_flag::opening;
    launch();
    CHECK(isAllowed(1));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_AllowOnlyAutosaveDuringCampaignAirStrike", "[io][save][flyer]")
{
    game->session.flags = 0;
    launch();
    CHECK_FALSE(isAllowed(1));
    CHECK(isAllowed(0));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_AllowManualCampaignSaveAfterRecall", "[io][save][flyer]")
{
    game->session.flags = 0;
    CHECK(isAllowed(1));
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RejectParkedFlyerOutsideParkingTile", "[io][save][flyer]")
{
    const int x = GENERATE(0, 1);
    checkDamage(
        [x](auto & battle)
        {
            auto & unit = savedFlyer(battle).unit;
            unit.flags |= unit_flag::destroyed;
            unit.x = x;
            unit.y = x == 0 ? -1 : -2;
            unit.goalX = 0;
            unit.goalY = -2;
        },
        "position");
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RejectParkedStrikeCraftWithAnotherGoal", "[io][save][flyer]")
{
    const bool wrongColumn = GENERATE(false, true);
    checkDamage(
        [wrongColumn](auto & battle)
        {
            auto & unit = savedFlyer(battle).unit;
            unit.flags |= unit_flag::destroyed;
            unit.x = 0;
            unit.y = -2;
            unit.goalX = wrongColumn ? 1 : 0;
            unit.goalY = wrongColumn ? -2 : -1;
        },
        "position");
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RejectIllegalStrikeCraftAltitude", "[io][save][flyer]")
{
    const uint32_t altitude = GENERATE(0U, 15U, 257U, 272U);
    CAPTURE(altitude);
    checkDamage([altitude](auto & battle) { savedFlyer(battle).flyer->altitude = altitude; }, "altitude");
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RejectStrikeCraftWithoutItsFlag", "[io][save][flyer]")
{
    checkDamage([](auto & battle) { savedFlyer(battle).unit.flags &= ~unit_flag::strikeCraft; }, "flags");
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RejectParkedStrikeCraftOnTheMap", "[io][save][flyer]")
{
    checkDamage([](auto & battle) { savedFlyer(battle).unit.flags |= unit_flag::destroyed; }, "altitude");
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RestoreReturningStrikeCraftOffMap", "[io][save][flyer]")
{
    const auto repairs = load(
        [](auto & battle)
        {
            auto & unit = savedFlyer(battle).unit;
            unit.flags |= unit_flag::destroyed;
            unit.x = unit.goalX = 0;
            unit.y = unit.goalY = -2;
            unit.frame = board::standing(board::west);
            battle.selection.selected = 18;
        });
    REQUIRE(repairs);
    const auto & parked = game->session.units.at(1);
    REQUIRE(parked.id == UnitId{23});
    CHECK(parked.recallFrame == board::standing(board::west));
    CHECK(game->session.battle->airStrikeUnit == nullptr);
    CHECK(game->session.battle->priorSelection == -1);
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RejectParkedStrikeCraftBelowCruiseAltitude", "[io][save][flyer]")
{
    checkDamage(
        [](auto & battle)
        {
            auto & flight = savedFlyer(battle);
            flight.unit.flags |= unit_flag::destroyed;
            flight.unit.x = flight.unit.goalX = 0;
            flight.unit.y = flight.unit.goalY = -2;
            flight.unit.frame = board::standing(board::west);
            flight.flyer->altitude = 240;
        },
        "altitude 240 at 0, -2");
}

TEST_CASE_METHOD(CampaignFlight, "LoadSlot_Should_RejectAirborneEnemyStrikeCraftInCampaign", "[io][save][flyer]")
{
    checkFailure(loadEdited(replaceEnemyWithFlyer), "altitude 256 at 35, 10");
}

TEST_CASE_METHOD(CampaignFlight, "LoadSlot_Should_RejectReturningStrikeCraftOnFirstTurn", "[io][save][flyer]")
{
    session.turn = 1;
    checkFailure(loadEdited(parkEnemyFlyer), "altitude 256 at 0, -2");
}

TEST_CASE_METHOD(CampaignFlight, "LoadSlot_Should_KeepUnusedStrikeCraftAboveCruiseOnFirstTurn", "[io][save][flyer]")
{
    session.turn = 1;
    const int frame = GENERATE(board::standing(2), board::standing(board::west));
    const auto loaded = loadEdited(
        [frame](auto & saved)
        {
            parkEnemyFlyer(saved);
            auto & craft = unitOf(*saved.battle, 1);
            craft.unit.frame = frame;
            craft.flyer->altitude = 272;
        });
    INFO((loaded ? std::string{} : loaded.error().detail));
    REQUIRE(loaded);
    CHECK(session.units.at(1).altitude == 272);
    CHECK(session.units.at(1).recallFrame == 0);
}

TEST_CASE_METHOD(CampaignFlight, "LoadSlot_Should_RestoreReturningStrikeCraftOnSecondTurn", "[io][save][flyer]")
{
    session.turn = 2;
    const auto loaded = loadEdited(parkEnemyFlyer);
    INFO((loaded ? std::string{} : loaded.error().detail));
    REQUIRE(loaded);
    CHECK(session.units.at(1).recallFrame == board::standing(2));
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RestoreDefendingFlyerReturningEast", "[io][save][flyer]")
{
    write("spmarine.res", resources({{"OrkBrief", deploymentDialog()}}));
    auto & session = game->session;
    std::swap(session.armies.front(), session.armies.at(1));
    session.armyType = session.armies.at(1).armyType;
    for (auto & unit : session.allUnits())
    {
        unit.armyIndex = 1 - unit.armyIndex;
    }
    auto & craft = session.units.at(2);
    craft.flags |= unit_flag::destroyed;
    craft.position.x = 0;
    craft.position.y = -2;
    craft.route.goal = craft.position;
    craft.recallFrame = board::standing(2);
    session.selected = 1;
    session.battle->airStrikeUnit = nullptr;
    session.battle->priorSelection = -1;
    const auto loaded = load();
    INFO((loaded ? std::string{} : loaded.error().detail));
    REQUIRE(loaded);
    REQUIRE(session.units.at(2).id == UnitId{23});
    CHECK(session.units.at(2).recallFrame == board::standing(2));
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_AcceptLandedTransportFlyer", "[io][save][flyer]")
{
    flyer.flags = unit_type_flag::flyer;
    const auto loaded = load(
        [](auto & battle)
        {
            auto & detachment = battle.players.front().companies.front().detachments.back();
            detachment.detachment.flags &= ~detachment_flag::parked;
            auto & transport = savedFlyer(battle);
            transport.unit.flags &= ~unit_flag::strikeCraft;
            transport.flyer->altitude = 0;
            battle.selection.priorSelection = 0;
        });
    REQUIRE(loaded);
    CHECK(game->session.units.at(1).altitude == 0);
    CHECK(game->session.battle->airStrikeUnit == nullptr);
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_RejectParkedStrikeCraftWithAnOnMapGoal", "[io][save][flyer]")
{
    checkDamage(
        [](auto & battle)
        {
            auto & unit = savedFlyer(battle).unit;
            unit.flags |= unit_flag::destroyed;
            unit.x = 0;
            unit.y = -2;
            unit.goalX = 0;
        },
        "position 0, -2");
}

TEST_CASE_METHOD(SavedFlight, "LoadSlot_Should_ParkStrikeCraftBelongingToTheOtherPlayer", "[io][save][flyer]")
{
    const auto repairs = load(
        [](auto & battle)
        {
            battle.battle.viewer = 1;
            battle.battle.currentPlayer = 1;
            battle.selection.selected = 19;
            battle.selection.priorSelection = 0;
        });
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"flyer 23 was in the air without an order"});
    CHECK(game->session.battle->airStrikeUnit == nullptr);
    const auto & parked = game->session.units.at(1);
    REQUIRE(parked.id == UnitId{23});
    CHECK(parked.position.x == 0);
    CHECK(parked.position.y == -2);
}
