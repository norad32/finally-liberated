#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "support/edited_battle.hpp"
#include "support/tactical_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <string>

namespace
{

using test_support::EditedBattle;
using test_support::TacticalSave;

} // namespace

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectVehicleWithSquadData", "[io][save][tactical]")
{
    game->session.units.front().flags |= unit_flag::squad;
    checkFailure(load(), "for unit type 1");
}

TEST_CASE_METHOD(EditedBattle, "SaveSlot_Should_RefuseUnknownUnitClass", "[io][save][tactical]")
{
    type.flags = 0;
    const auto saved = saveSlot(game.get(), 2, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Busy);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnknownUnitClass", "[io][save][tactical]")
{
    type.flags = 0;
    checkFailure(load(), "unit type 1 don't fit");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RestoreHiddenOrdinaryVehicleToMap", "[io][save][tactical]")
{
    type.flags = unit_type_flag::vehicle;
    game->session.units.front().flags |= unit_flag::embarked;
    const auto repairs = load();
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"army 1, detachment 1, unit 1: unit type 1 was hidden"});
    CHECK((game->session.units.front().flags & unit_flag::embarked) == 0U);
}

TEST_CASE_METHOD(EditedBattle, "SaveSlot_Should_RefuseTitanWithUnequippedWeaponSlot", "[io][save][tactical]")
{
    type.flags = 0x70U | unit_type_flag::hasOptionalWeapons;
    type.count = 1;
    type.weapons.front() = -1;
    const auto saved = saveSlot(game.get(), 2, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Busy);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectEmbarkedSquadWithoutTransport", "[io][save][tactical]")
{
    type.flags = unit_type_flag::infantry;
    for (auto & unit : game->session.allUnits())
    {
        unit.flags |= unit_flag::squad;
    }
    checkDamage(
        [](auto & battle)
        {
            auto & passenger = unitOf(battle, 0);
            passenger.unit.flags |= unit_flag::embarked;
            passenger.squad->transport = 42;
        },
        "a passenger has no transport");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_KeepHitsTakenByWalkerOrSuperHeavy", "[io][save][tactical]")
{
    type.flags = GENERATE(0x40U, 0x60U);
    type.hits = 3;
    for (auto & unit : game->session.allUnits())
    {
        unit.flags |= unit_flag::multipleHits;
    }
    game->session.units.front().hitsTaken = 2;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->session.units.front().hitsTaken == 2);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_ClearMovementPointsAndShots_If_LauncherIsDone", "[io][save][tactical]")
{
    type.key = 3122;
    type.flags = unit_type_flag::vehicle;
    const auto repairs = load(
        [](auto & battle)
        {
            auto & unit = unitOf(battle, 0).unit;
            unit.flags |= unit_flag::embarked | unit_flag::done;
            unit.shotsRemaining = 0x100;
            unit.snapFireShots = 1;
        });
    REQUIRE(repairs);
    const auto & launcher = game->session.units.front();
    CHECK(launcher.movementPoints == 0);
    CHECK(launcher.shotsRemaining == 0);
    CHECK(launcher.snapFireShots == 0);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_RejectEmbarkationInProgress", "[io][save][tactical]")
{
    first.transferAction = 1;
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_ProtectAutosave_If_SecondUnitIsEmbarking", "[io][save][tactical]")
{
    write("0.dat", "previous");
    second.transferAction = 1;
    REQUIRE_FALSE(isAllowed());
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_IgnoreMotionOfDetachedUnit", "[io][save][tactical]")
{
    first.detached = true;
    first.route.active = true;
    CHECK(isAllowed());
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_SelectNothing_If_SelectedUnitIsLost", "[io][save][tactical]")
{
    first.detached = true;
    session.battle->noSelection = false;
    session.selected = 0;
    REQUIRE(store());
    // The selection comes before three more words, the number of fields and two empty lists.
    const auto data = read("0.dat");
    CHECK(data.substr(data.size() - 24, 4) == std::string(4, '\0'));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_AcceptVehicleRecoil_If_QuickBattleIsAutosaved", "[io][save][tactical]")
{
    first.recoil = 0x20;
    CHECK(isAllowed());
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepContactFrame_If_RegionalCombatantIsAutosaved", "[io][save][tactical]")
{
    session.flags = 0;
    session.campaignRegimentCount = 1;
    session.armies.front().companies = 1;
    session.scenes_seen = 3;
    session.difficulty = 75;
    session.battle->combatant.at(1) = 1;
    second.recoil = 0x100;
    second.position.facing = 5;
    REQUIRE(store());
    const auto data = read("0.dat");
    CHECK(data.substr(data.size() - 24 - 8, 2) == "\x05\x01");
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_PlaceEquipmentBeforeNextUnitHeader", "[io][save][tactical]")
{
    type.flags = 0x40U;
    first.flags = unit_flag::multipleHits;
    second.flags = unit_flag::multipleHits;
    second.position.x = 27;
    // Both shield records add eight bytes to their 56-byte unit headers.
    CHECK(players().at(64 + 64 + 34 + 42 + 64) == 27);
}
