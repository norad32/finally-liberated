#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "support/battle_save.hpp"
#include "support/campaign_battle.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::EditedBattle;

struct LastRun : test_support::CampaignBattle
{
    Unit & vehicle = session.units.front();

    LastRun()
    {
        vehicle.flags &= ~unit_flag::acted;
        vehicle.position.facing = board::advancing;
        vehicle.route.count = 1;
        vehicle.route.runs.front() = {.length = 2, .direction = 0};
        vehicle.route.goal.y = 58;
    }
};

struct UnitSave : test_support::BattleSave
{
    UnitType type{.key = 101, .flags = 0x20U};
    const DetachmentCard card{.key = 123, .count = 1, .unitTypes = {&type}};
    Unit & unit = game->session.units.front();

    UnitSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 1;
        session.count = 1;
        unit.unitType = &type;
        unit.armyIndex = 1;
        unit.position = {.x = 26, .y = 34, .facing = 20};
        unit.route.goal = unit.position;
    }

    [[nodiscard]] std::string savedUnit() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // A single vehicle without an extension, then selection and two empty lists.
        constexpr size_t headerBytes = 56;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= headerBytes + tailBytes);
        return data.substr(data.size() - headerBytes - tailBytes, headerBytes);
    }
};

} // namespace

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_RetainLastRunToCampaignGoal", "[io][save][unit]")
{
    reload();
    REQUIRE(vehicle.route.count == 1);
    CHECK(vehicle.route.runs.front().length == 2);
    CHECK(vehicle.route.goal.y == 58);
    CHECK_FALSE(vehicle.route.active);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_DiscardRunThatMissesGoal", "[io][save][unit]")
{
    const bool wrongRow = GENERATE(false, true);
    auto & goal = vehicle.route.goal;
    (wrongRow ? goal.y : goal.x)++;
    reload();
    CHECK(vehicle.route.count == 0);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_DiscardRunLeavingMap", "[io][save][unit]")
{
    vehicle.route.runs.front().length = 100;
    reload();
    CHECK(vehicle.route.count == 0);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_DiscardRunWithUnknownDirection", "[io][save][unit]")
{
    vehicle.route.runs.front().direction = 8;
    reload();
    CHECK(vehicle.route.count == 0);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_DiscardRunWithoutSteps", "[io][save][unit]")
{
    vehicle.route.runs.front().length = 0;
    reload();
    CHECK(vehicle.route.count == 0);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_DiscardRunBeforeFirstCampaignTurn", "[io][save][unit]")
{
    session.campaignTurn = 0;
    reload();
    CHECK(vehicle.route.count == 0);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_KeepRunWithoutRestartingVehicle", "[io][save][unit]")
{
    vehicle.position.facing = GENERATE(board::standing(0), board::withFacing(board::advancing, 1));
    reload();
    CHECK(vehicle.route.count == 1);
    CHECK_FALSE(vehicle.route.active);
    CHECK_FALSE(vehicle.route.rotating);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_RestVehicleWithUnfinishedWalkingFrame", "[io][save][unit]")
{
    REQUIRE(load([](auto & battle) { unitOf(battle, 0).unit.frame = board::standing(0); }));
    CHECK(vehicle.route.count == 1);
    CHECK_FALSE(vehicle.route.active);
    CHECK_FALSE(vehicle.route.rotating);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_DiscardRunOfHiddenLauncher", "[io][save][unit]")
{
    type.key = 3122;
    type.flags = unit_type_flag::vehicle;
    vehicle.flags |= unit_flag::embarked;
    reload();
    CHECK(vehicle.route.count == 0);
}

TEST_CASE_METHOD(LastRun, "LoadSlot_Should_LetArrivedVehicleRestAtItsGoal", "[io][save][unit]")
{
    vehicle.route.count = 0;
    vehicle.route.goal = vehicle.position;
    vehicle.route.active = GENERATE(false, true);
    reload();
    CHECK_FALSE(vehicle.route.active);
    CHECK(vehicle.position.x == vehicle.route.goal.x);
    CHECK(vehicle.position.y == vehicle.route.goal.y);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectReplacementOnOrdinaryVehicle", "[io][save][unit]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).unit.replacement = 1070; }, "replacement weapon 1070");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_IdentifyUnknownDeathstrikeMissile", "[io][save][unit]")
{
    type.key = unit_key::deathstrike;
    type.flags = unit_type_flag::vehicle;
    const uint32_t key = GENERATE(999U, 32768U);
    const auto loaded = load([key](auto & battle) { unitOf(battle, 0).unit.replacement = key; });
    checkFailure(loaded, "unknown weapon", LoadFailure::ContentMissing);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RestoreDeathstrikeMissileInOneShotWeaponBank", "[io][save][unit]")
{
    Weapon missile{.key = 1003, .flags = 0x80000};
    game->catalogue.weapons = &missile;
    game->catalogue.weapon_count = 1;
    type.key = unit_key::deathstrike;
    type.flags = unit_type_flag::vehicle | unit_type_flag::hasOptionalWeapons;
    type.count = 2;
    type.weapons = {-2, -1};
    for (auto & unit : game->session.allUnits())
    {
        unit.replacement = &missile;
    }
    game->session.units.front().flags |= unit_flag::embarked;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->session.units.front().replacement == &missile);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnitNumberThatWouldWrapOnSelection", "[io][save][unit]")
{
    checkDamage([](auto & battle) { unitOf(battle, 1).unit.id = UINT32_MAX; }, "unit number 4294967295");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectMoreEngagementsThanUnits", "[io][save][unit]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).unit.engagements = UINT16_MAX; }, "engagements 65535");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDestroyedVehicleAmongSurvivors", "[io][save][unit]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).unit.flags |= unit_flag::destroyed; }, "unit 1: flags");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectVehicleGoalOutsideMap", "[io][save][unit]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).unit.goalX = -1; }, "position -1, 60");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectMovementPointsBeyondMaximumRoll", "[io][save][unit]")
{
    type.flags |= unit_type_flag::variableMovementRate;
    checkDamage([](auto & battle) { unitOf(battle, 0).unit.movementPoints = 27; }, "movement points 27 instead of at most 26");
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_KeepShotsRemainingSeparateFromSnapFireShots", "[io][save][unit]")
{
    unit.shotsRemaining = 0x2112;
    unit.snapFireShots = 0x1001;
    CHECK(savedUnit().substr(10, 4) == "\x12\x21\x01\x10"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_KeepSignedFormationOffsets", "[io][save][unit]")
{
    unit.formationX = -30;
    unit.formationY = -3;
    CHECK(savedUnit().substr(16, 4) == "\xe2\xff\xfd\xff"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_KeepRouteGoal_If_NoRunsRemain", "[io][save][unit]")
{
    unit.route.goal = {.x = 35, .y = 36};
    CHECK(savedUnit().substr(20, 4) == "\x23\0\x24\0"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_PreserveUnusedRouteBytes", "[io][save][unit]")
{
    unit.route.runs.front() = {.length = 1, .direction = 4};
    unit.route.runs.back() = {.length = 254, .direction = 255};
    CHECK(savedUnit().substr(28, 16) == "\x01\x04\0\0\0\0\0\0\0\0\0\0\0\0\xfe\xff"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_WriteReplacementWeaponKey_If_LauncherIsEquipped", "[io][save][unit]")
{
    const Weapon missile{.key = 1072};
    type = {.key = 1106, .flags = 0x50U};
    unit.replacement = &missile;
    CHECK(savedUnit().substr(44, 4) == "\x30\x04\0\0"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_PreserveAutosave_If_LauncherHasNoReplacement", "[io][save][unit]")
{
    write("0.dat", "previous");
    type = {.key = 1106, .flags = 0x50U};
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_UseFacingForStationaryVehicleFrame", "[io][save][unit]")
{
    CHECK(savedUnit().substr(48, 2) == "\x04\0"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_StoreFullUnitIdWithoutSelectionBias", "[io][save][unit]")
{
    unit.id = UnitId{0x87654321U};
    CHECK(savedUnit().substr(50, 4) == "\x21\x43\x65\x87"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_PreserveCloseCombatEngagementCount", "[io][save][unit]")
{
    unit.engagements = 3;
    CHECK(savedUnit().ends_with("\x03\0"sv));
}
