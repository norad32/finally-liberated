#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/load_log.hpp"
#include "io/save/squad_pose.hpp"
#include "support/quick_battle.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

// Changes values of a finished save and loads it.
struct Repair : test_support::QuickBattle
{
    [[nodiscard]] Repairs loadChanged(auto change) const
    {
        saveAndExit();
        const auto data = read("2.dat");
        const std::vector<uint8_t> bytes{data.begin(), data.end()};
        auto saved = save_io::decodeSave(bytes);
        REQUIRE(saved);
        REQUIRE(saved->battle.transform(
            [&change](auto & battle)
            {
                change(battle);
                return true;
            }));
        const auto changed = save_io::encodeSave(*saved);
        write("2.dat", std::string{changed.begin(), changed.end()});
        const auto loaded = loadSlot(game.get(), 2);
        REQUIRE((loaded ? std::string{} : loaded.error().detail).empty());
        return loaded.value_or(Repairs{});
    }

    static save_io::SavedUnit & unitOf(save_io::SavedBattle & battle, int armyIndex)
    {
        return battle.players.at(armyIndex).companies.front().detachments.front().units.front();
    }

    static bool mentions(const Repairs & repairs, std::string_view text)
    {
        return std::ranges::any_of(repairs, [text](const std::string & repair) { return repair.contains(text); });
    }
};

} // namespace

TEST_CASE_METHOD(Repair, "LoadSlot_Should_ReportNothing_If_SaveIsIntact", "[io][save][repair]")
{
    CHECK(loadChanged([](const save_io::SavedBattle &) {}).empty());
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_ReportExtraBytes", "[io][save][repair]")
{
    saveAndExit();
    write("2.dat", read("2.dat") + "end");
    const auto loaded = loadSlot(game.get(), 2);
    REQUIRE(loaded);
    CHECK(*loaded == Repairs{"3 unknown bytes at the end"});
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_KeepOnlyWrecksOfKnownUnitsOnTheMap", "[io][save][repair]")
{
    const auto repairs = loadChanged(
        [](save_io::SavedBattle & battle)
        {
            battle.losses = {
                {.column = 4, .row = 3, .x = 128, .y = 96, .unitType = 1, .frame = board::wreck},
                {.column = 4, .row = 3, .x = 128, .y = 96, .unitType = 77, .frame = board::wreck},
                {.column = 400, .row = 3, .x = 128, .y = 96, .unitType = 1, .frame = board::wreck},
            };
        });
    const Battle & battle = *game->session.battle;
    CHECK(battle.lossCount == 1);
    CHECK(battle.recordedCount == 1);
    CHECK(battle.losses.front().key == 1);
    CHECK(repairs == Repairs{"no wreck of unit type 77 at 4, 3", "no wreck of unit type 1 at 400, 3"});
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_LeaveRoutedUnitWithoutMovementPoints", "[io][save][repair]")
{
    const auto repairs = loadChanged(
        [](save_io::SavedBattle & battle)
        {
            battle.battle.activity = std::to_underlying(BattleActivity::MovingRoutedUnits);
            unitOf(battle, 0).unit.flags |= unit_flag::routed | unit_flag::routMovePending;
        });
    CHECK(game->session.units.front().movementPoints == 0);
    CHECK(repairs == Repairs{"movement points of a routed unit 10 instead of 0"});
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_SelectFlyerInTheAir", "[io][save][repair]")
{
    addActiveAirStrike();
    const auto repairs = loadChanged([](save_io::SavedBattle & battle) { battle.selection.selected = 18; });
    const Unit & selected = game->session.units.at(game->session.selected);
    CHECK(selected.id == UnitId{23});
    CHECK(game->session.battle->airStrikeUnit == &selected);
    CHECK(repairs == Repairs{"flyer 23 was in the air without being selected"});
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_ReturnToFirstUnit_If_UnitBeforeAirStrikeIsHostile", "[io][save][repair]")
{
    addActiveAirStrike();
    const auto repairs = loadChanged([](save_io::SavedBattle & battle) { battle.selection.priorSelection = 19; });
    CHECK(game->session.battle->priorSelection == 0);
    CHECK(repairs == Repairs{"unit before the air strike 19 instead of 18"});
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_KeepBytesAfterNameOfArmyLeader", "[io][save][repair]")
{
    const auto repairs =
        loadChanged([](save_io::SavedBattle & battle) { battle.players.front().player.armyLeader.back() = 3; });
    CHECK(repairs.empty());
    CHECK(game->session.armies.front().armyLeader.back() == 3);
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_EndNameOfArmyLeader", "[io][save][repair]")
{
    const auto repairs = loadChanged([](save_io::SavedBattle & battle) { battle.players.front().player.armyLeader.fill('A'); });
    CHECK(repairs == Repairs{"army 1: the army leader's name has no end"});
    CHECK(game->session.armies.front().armyLeader.back() == '\0');
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_DetermineDeflectorShieldsFromUnits", "[io][save][repair]")
{
    const auto repairs = loadChanged([](save_io::SavedBattle & battle) { battle.battle.deflectorShields = 1; });
    CHECK_FALSE(game->session.battle->deflectorShields);
    CHECK(repairs == Repairs{"deflector shields 1 instead of 0"});
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_ShowVehicle_If_ItIsNoLauncher", "[io][save][repair]")
{
    const auto repairs =
        loadChanged([](save_io::SavedBattle & battle) { unitOf(battle, 0).unit.flags |= unit_flag::embarked; });
    CHECK((game->session.units.front().flags & unit_flag::embarked) == 0U);
    CHECK(mentions(repairs, "unit 1: unit type 1 was hidden"));
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_KeepOnlyThirdWeaponOfExpendedLauncher", "[io][save][repair]")
{
    type.key = 3122;
    type.flags = std::to_underlying(UnitClass::Vehicle) << 4U;
    const auto repairs = loadChanged(
        [](save_io::SavedBattle & battle)
        {
            auto & unit = unitOf(battle, 0).unit;
            unit.flags |= unit_flag::embarked;
            unit.shotsRemaining = 0x101;
            unit.snapFireShots = 1;
        });
    const Unit & launcher = game->session.units.front();
    CHECK((launcher.flags & unit_flag::embarked) != 0U);
    CHECK(launcher.shotsRemaining == 0x100);
    CHECK(launcher.snapFireShots == 0);
    CHECK(repairs.size() == 2);
}

TEST_CASE_METHOD(Repair, "LoadSlot_Should_NameBothEdges_If_ArmyStandsElsewhere", "[io][save][repair]")
{
    const auto repairs = loadChanged([](save_io::SavedBattle & battle) { battle.players.at(1).player.edgeX = 99; });
    CHECK(repairs.size() == 1);
    CHECK(mentions(repairs, "army 2: edge 99, "));
}

namespace
{

struct SquadRepair
{
    static constexpr int infantrySize = 5;
    Unit unit{};
    save_io::battle_file::SquadRecord record;
    save_io::LoadLog log;

    SquadRepair()
    {
        unit.squadMemberDelays.fill(1);
        record = save_io::captureSquadPose(unit);
    }
};

} // namespace

TEST_CASE_METHOD(SquadRepair, "RestoreSquadPose_Should_ReportNothing_If_RecordIsIntact", "[io][save][repair]")
{
    restoreSquadPose(log, record, unit, infantrySize);
    CHECK(log.repairs().empty());
}

TEST_CASE_METHOD(SquadRepair, "RestoreSquadPose_Should_UseFirstPositions_If_CopiesDiffer", "[io][save][repair]")
{
    record.memberOffsetsX.front() = 7;
    restoreSquadPose(log, record, unit, infantrySize);
    CHECK(unit.memberOffsets.front().front() == 7);
    CHECK(log.repairs() == Repairs{"the two copies of the squad member positions differ"});
}

TEST_CASE_METHOD(SquadRepair, "RestoreSquadPose_Should_CountSquadMembers", "[io][save][repair]")
{
    record.squadMembers = 0x0ff0;
    restoreSquadPose(log, record, unit, infantrySize);
    CHECK_FALSE(unit.isAlive(0));
    CHECK(unit.isAlive(1));
    CHECK(log.repairs() == Repairs{"squad members 5 instead of 3"});
}

TEST_CASE_METHOD(SquadRepair, "RestoreSquadPose_Should_PutSquadOnFoot_If_TransportIsMissing", "[io][save][repair]")
{
    unit.flags |= unit_flag::embarked;
    restoreSquadPose(log, record, unit, infantrySize);
    CHECK((unit.flags & unit_flag::embarked) == 0U);
    CHECK(log.repairs() == Repairs{"transport 0 doesn't carry the squad"});
}
