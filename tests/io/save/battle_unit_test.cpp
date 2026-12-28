#include "fl/battle/unit.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "support/tactical_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>

namespace
{

using test_support::TacticalSave;

} // namespace

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_RejectEmbarkationInProgress", "[io][save][tactical]")
{
    first.transferAction = 1;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_ProtectAutosave_If_SecondUnitIsBoarding", "[io][save][tactical]")
{
    write("0.dat", "previous");
    second.transferAction = 1;
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_IgnoreMotionOfDetachedUnit", "[io][save][tactical]")
{
    first.detached = true;
    first.route.active = true;
    CHECK(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_SelectNothing_If_SelectedUnitIsLost", "[io][save][tactical]")
{
    first.detached = true;
    session.battle->noSelection = false;
    session.selected = 0;
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    // The selection comes before three more words, the number of fields and two empty lists.
    const auto data = read("0.dat");
    CHECK(data.substr(data.size() - 24, 4) == std::string(4, '\0'));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_AcceptVehicleRecoil_If_QuickBattleIsAutosaved", "[io][save][tactical]")
{
    first.recoil = 0x20;
    CHECK(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepContactFrame_If_RegionalCombatantIsAutosaved", "[io][save][tactical]")
{
    session.flags = 0;
    session.forceCount = 1;
    session.armies.front().companies = 1;
    session.scenes_seen = 3;
    session.difficulty = 75;
    session.battle->combatant.at(1) = 1;
    second.recoil = 0x100;
    second.position.facing = 5;
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    const auto data = read("0.dat");
    CHECK(data.substr(data.size() - 24 - 8, 2) == "\x05\x01");
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_PlaceEquipmentBeforeNextUnitHeader", "[io][save][tactical]")
{
    type.flags = 0x40U;
    first.flags = unit_flag::shielded;
    second.flags = unit_flag::shielded;
    second.position.x = 27;
    // Both shield records add eight bytes to their 56-byte unit headers.
    CHECK(players().at(64 + 64 + 34 + 42 + 64) == 27);
}
