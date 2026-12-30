#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/announcements.hpp"
#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/campaign_save.hpp"
#include "support/quick_battle.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <utility>

namespace
{

struct StagedSave : test_support::CampaignSave
{
    // The only enemy regiment has no units, so the battle can't be restored.
    StagedSave()
    {
        session.armies.front().companies = 0;
        session.regions.front().garrisonCount = 1;
        session.regions.front().garrisonData = save_io::encode(save_io::SavedRegiment{});
    }
};

using test_support::QuickBattle;

} // namespace

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_RetainHotseatSaveAfterSourceRemoval", "[io][save][staging][roundtrip]")
{
    saveAndExit();
    auto original = read("2.dat");
    // Mark the unused campaign data in the session header so rebuilding it from defaults would be visible.
    original.at(48) = 42;
    write("2.dat", original);
    REQUIRE(loadSlot(game.get(), 2));
    REQUIRE(std::filesystem::remove(root / "2.dat"));
    const auto restored = resave();
    CHECK(std::ranges::equal(restored, original));
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_KeepSelection_If_NoBattleIsRunning", "[io][save][staging]")
{
    game->session.units.front().movementPoints = 0;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK_FALSE(game->session.battle->noSelection);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_ForgetSelection_If_BattleIsRunning", "[io][save][staging]")
{
    game->session.units.front().movementPoints = 0;
    REQUIRE(saveSlot(game.get(), 2, "Battle"));
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->session.battle->noSelection);
}

namespace
{

struct SecondPlayer : QuickBattle
{
    static constexpr size_t firstRoster = 2331;

    SecondPlayer()
    {
        auto & session = game->session;
        setOnlyHuman(session, 1);
        session.viewer = session.currentPlayer = 1;
        session.selected = 1;
        session.armies.front().resourcePoints = 1000;
        session.armies.front().detachmentFlags.front() = 0x80U;
    }
};

} // namespace

TEST_CASE_METHOD(SecondPlayer, "LoadSlot_Should_RetainSave_If_ComputerPlaysFirst", "[io][save][staging][roundtrip]")
{
    saveAndExit();
    const auto original = read("2.dat");
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(std::ranges::equal(resave(), original));
}

TEST_CASE_METHOD(SecondPlayer, "LoadSlot_Should_ReturnControlToSecondPlayer_If_ComputerPlaysFirst", "[io][save][staging]")
{
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->session.viewer == 1);
}

TEST_CASE_METHOD(SecondPlayer, "LoadSlot_Should_RejectSave_If_NoHumanRosterExists", "[io][save][staging]")
{
    saveAndExit();
    auto damaged = read("2.dat");
    REQUIRE(damaged.at(firstRoster) == 0);
    REQUIRE(damaged.at(firstRoster + 4) == 1);
    damaged.at(firstRoster + 4) = 0;
    write("2.dat", damaged);
    CHECK_FALSE(loadSlot(game.get(), 2));
}

namespace
{

// Two humans on different sides, each with a computer ally.
struct FourArmies : QuickBattle
{
    FourArmies()
    {
        auto & session = game->session;
        session.armyCount = 4;

        for (int armyIndex = 2; armyIndex < 4; armyIndex++)
        {
            auto & army = session.armies.at(armyIndex);
            army = {
                .moraleScore = 100,
                .resourcePoints = 1000,
                .armyType = session.armies.at(armyIndex - 2).armyType,
                .companies = 1,
            };
            army.cards.front() = &cards.front();
            army.detachmentSlots.front() = 1;
            army.baseline.front() = 100;
            army.detachmentFlags.front() = 0x80U;
            auto & unit = session.units.at(armyIndex) = session.units.at(armyIndex - 2);
            unit.armyIndex = armyIndex;
            unit.id = UnitId{static_cast<uint32_t>(17 + armyIndex)};
            unit.position.x = unit.route.goal.x = 50;
            unit.movementPoints = 0;
        }

        for (Unit & unit : std::span{session.units}.first(4))
        {
            unit.flags = 0xf; // All four players see every vehicle.
        }

        session.count = 4;
    }
};

} // namespace

TEST_CASE_METHOD(FourArmies, "LoadSlot_Should_RetainSave_If_FourArmiesFight", "[io][save][staging][roundtrip]")
{
    saveAndExit();
    const auto original = read("2.dat");
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->session.armyCount == 4);
    CHECK(std::ranges::equal(resave(), original));
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_AcceptVehicle_If_ItsChargeFailed", "[io][save][staging]")
{
    game->session.units.front().position.facing = board::charging;
    saveAndExit();
    CHECK(loadSlot(game.get(), 2));
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_AllowResavingAnActiveAirStrike", "[io][save][staging][flyer]")
{
    addActiveAirStrike();
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(saveSlot(game.get(), 1, "Flight"));
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_KeepActiveStrikeCraftSelected_If_BattleIsRunning", "[io][save][staging][flyer]")
{
    addActiveAirStrike();
    REQUIRE(saveSlot(game.get(), 2, "Strike"));
    REQUIRE(loadSlot(game.get(), 2));
    const auto & session = game->session;
    CHECK_FALSE(session.battle->noSelection);
    CHECK(session.battle->airStrikeUnit == &session.units.at(session.selected));
    CHECK(session.units.at(session.selected).id == UnitId{23});
}

TEST_CASE_METHOD(QuickBattle,
                 "LoadSlot_Should_KeepQuickBattleResourcePoints_If_OnlySaveSlotHeaderRemains",
                 "[io][save][staging]")
{
    const auto saved = captureSave(*game, 2, "Battle");
    REQUIRE(saved);
    const auto bytes = save_io::encode(saved->saveSlotRecord);
    write("2.dat", std::string{bytes.begin(), bytes.end()});
    game->session.resourcePoints = 1500;
    REQUIRE_FALSE(loadSlot(game.get(), 2));
    CHECK(game->session.resourcePoints == 1500);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_RejectBattleWithoutDeploymentResources", "[io][save][staging]")
{
    saveAndExit();
    REQUIRE(std::filesystem::remove(root / "spmarine.res"));
    const auto loaded = loadSlot(game.get(), 2);
    REQUIRE_FALSE(loaded);
    CHECK(loaded.error().kind == LoadFailure::ContentMissing);
    CHECK_FALSE(game->session.battle);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_AcceptZoomOutInRestoredBattle", "[io][save][staging]")
{
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    handleInput(game.get(), {.type = EventType::Key, .key = 'x'});
    const auto zoomed = resave();
    CHECK(zoomed.at(zoomOffset) == 4);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_RestoreSavedZoomOverActiveBattle", "[io][save][staging]")
{
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    handleInput(game.get(), {.type = EventType::Key, .key = 'x'});
    const auto zoomed = resave();
    REQUIRE(zoomed.at(zoomOffset) == 4);
    REQUIRE(loadSlot(game.get(), 2));
    const auto restored = resave();
    CHECK(restored.at(zoomOffset) == 8);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_PreserveActiveBattle_If_SpritePreparationFails", "[io][save][staging]")
{
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    handleInput(game.get(), {.type = EventType::Key, .key = 'x'});
    const auto before = resave();
    REQUIRE(before.at(zoomOffset) == 4);
    REQUIRE(std::filesystem::remove(root / "set.muk"));
    REQUIRE_FALSE(loadSlot(game.get(), 2));
    const auto after = captureSave(*game, 1, "Battle");
    REQUIRE(after);
    const auto bytes = save_io::encodeSave(*after);
    CHECK(std::string{bytes.begin(), bytes.end()} == before);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_HandControlToSecondPlayerAfterTimedPrompt", "[io][save][staging]")
{
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    battle_announcements::listen(*game);
    endPlayerPhase(*game);
    REQUIRE(saveSlot(game.get(), 0, "Handover"));
    REQUIRE(loadSlot(game.get(), 0));
    pollGame(game.get(), 200);
    handleInput(game.get(), {.type = EventType::Key, .key = key_code::enter});
    const auto acknowledged = resave();
    CHECK(acknowledged.at(battleOffset) == 1);
}

TEST_CASE_METHOD(StagedSave, "LoadSlot_Should_PreserveActiveBattleAfterFailedRegionalLoad", "[io][save][staging]")
{
    const auto before = autosave();
    auto damaged = before;
    damaged.at(36) = 42;
    damaged.at(2327) = 1;
    write("1.dat", damaged);
    REQUIRE_FALSE(loadSlot(game.get(), 1));
    CHECK(autosave() == before);
}

TEST_CASE_METHOD(StagedSave, "LoadSlot_Should_KeepMenuResourcePoints_If_CompleteHeaderHasNoBody", "[io][save][staging]")
{
    auto truncated = autosave().substr(0, 2331);
    truncated.at(36) = 42;
    write("1.dat", truncated);
    auto battle = std::move(session.battle);
    REQUIRE_FALSE(loadSlot(game.get(), 1));
    session.battle = std::move(battle);
    CHECK(autosave().substr(36, 4) == std::string(4, '\0'));
}

TEST_CASE_METHOD(StagedSave, "SaveSlot_Should_PreserveManualSlot_If_PreflightFails", "[io][save][staging]")
{
    write("1.dat", "previous");
    REQUIRE_FALSE(saveSlot(game.get(), 1, "Campaign"));
    CHECK(read("1.dat") == "previous");
}

TEST_CASE_METHOD(StagedSave, "SaveSlot_Should_RemoveTemporaryFile_If_PreflightFails", "[io][save][staging]")
{
    REQUIRE_FALSE(saveSlot(game.get(), 1, "Campaign"));
    CHECK(std::filesystem::is_empty(root));
}

TEST_CASE_METHOD(StagedSave, "SaveSlot_Should_HidePreflightDrawsFromObserver", "[io][save][staging]")
{
    static std::string events;
    events.clear();
    game->random.observe = [](const char * site, uint32_t, uint32_t, int) { events += site; };
    REQUIRE_FALSE(saveSlot(game.get(), 1, "Campaign"));
    CHECK(events == "temporary_save:1");
}

TEST_CASE_METHOD(StagedSave, "LoadSlot_Should_ExposeEnemyDrawDuringActualLoad", "[io][save][staging]")
{
    write("1.dat", autosave());
    static std::string events;
    events.clear();
    game->random.observe = [](const char * site, uint32_t, uint32_t, int) { events += site; };
    REQUIRE_FALSE(loadSlot(game.get(), 1));
    CHECK(events == "load_region:1");
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_RestoreBattleType", "[io][save][staging][roundtrip]")
{
    const int scenario = GENERATE(0x2100, 0x3100, 0x4100);
    game->session.scenario = scenario;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->session.scenario == scenario);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_RejectUnknownBattleType", "[io][save][staging]")
{
    saveAndExit();
    auto data = read("2.dat");
    constexpr size_t battleType = 33;
    data.at(battleType) = 0x51;
    write("2.dat", data);
    CHECK_FALSE(loadSlot(game.get(), 2));
}

namespace
{

// Saves the battle in the middle of something and loads it again.
struct Interrupted : QuickBattle
{
    Unit & unit = game->session.units.front();

    [[nodiscard]] const Unit & reload()
    {
        saveAndExit();
        REQUIRE(loadSlot(game.get(), 2));
        return game->session.units.front();
    }

    static void checkStanding(const Unit & unit)
    {
        CHECK_FALSE(unit.route.active);
        CHECK(unit.route.count == 0);
        CHECK(unit.position.facing == board::standing(3));
    }
};

} // namespace

TEST_CASE_METHOD(Interrupted,
                 "LoadSlot_Should_LetVehicleStand_If_ItRanOutOfMovementWhileRotating",
                 "[io][save][staging][roundtrip]")
{
    unit.position.facing = board::withFacing(board::advancing, 3);
    unit.movementPoints = 0;
    checkStanding(reload());
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_LetVehicleStand_If_ItWasRotating", "[io][save][staging][roundtrip]")
{
    unit.position.facing = board::withFacing(board::advancing, 3);
    unit.route.active = unit.route.rotating = true;
    unit.route.facing = 1;
    unit.route.count = 2;
    checkStanding(reload());
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_LetVehicleStand_If_ItsWalkWasInterrupted", "[io][save][staging][roundtrip]")
{
    unit.position.facing = board::standing(3);
    unit.flags |= unit_flag::inTransit;
    const Unit & restored = reload();
    checkStanding(restored);
    CHECK((restored.flags & unit_flag::inTransit) == 0U);
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_FinishDetachment_If_ItWasLostInItsOwnPhase", "[io][save][staging][roundtrip]")
{
    auto & session = game->session;
    auto & army = session.armies.front();
    army.cards.at(1) = &cards.front();
    army.detachmentSlots.at(1) = 2;
    army.roster.serial.at(1) = 2;
    army.baseline.at(1) = 100;
    army.detachmentFlags.front() = detachment_flag::empty;
    Unit & survivor = session.units.at(session.count++);
    survivor = unit;
    survivor.detachment = 1;
    survivor.id = UnitId{23};
    survivor.position.y = survivor.route.goal.y = 50;
    unit.detached = true;
    unit.flags |= unit_flag::destroyed;
    session.selected = 2;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK((game->session.armies.front().detachmentFlags.front() & detachment_flag::done) != 0U);
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_SelectOwnUnit_If_EnemyUnitWasSelected", "[io][save][staging][roundtrip]")
{
    game->session.selected = 1;
    static_cast<void>(reload());
    CHECK(game->session.units.at(game->session.selected).armyIndex == game->session.viewer);
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_LoadBattle_If_FirstArmyIsLost", "[io][save][staging][roundtrip]")
{
    auto & session = game->session;
    unit.detached = true;
    unit.flags |= unit_flag::destroyed;
    session.armies.front().detachmentFlags.front() = detachment_flag::empty;
    session.armies.front().moraleScore = 0;
    session.selected = 1;
    session.battle->noSelection = true;
    saveAndExit();
    CHECK(loadSlot(game.get(), 2));
}

namespace
{

struct BrokenSave : QuickBattle
{
    static constexpr size_t versionOffset = 24;

    BrokenSave() { saveAndExit(); }

    void overwrite(size_t offset, char value) const
    {
        auto data = read("2.dat");
        data.at(offset) = value;
        write("2.dat", data);
    }

    [[nodiscard]] LoadError failure(int saveSlotNumber = 2) const
    {
        const auto loaded = loadSlot(game.get(), saveSlotNumber);
        REQUIRE_FALSE(loaded);
        return loaded.error();
    }
};

} // namespace

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_SayThatSaveIsMissing", "[io][save][staging]")
{
    CHECK(failure(3).kind == LoadFailure::Missing);
}

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_SayThatSaveIsTooShort", "[io][save][staging]")
{
    write("2.dat", read("2.dat").substr(0, battleOffset + 60));
    CHECK(failure().kind == LoadFailure::TooShort);
}

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_KeepResourcePoints_If_SaveSlotHeaderIsTruncated", "[io][save][staging]")
{
    game->session.resourcePoints = 1500;
    write("2.dat", read("2.dat").substr(0, versionOffset));
    CHECK(failure().kind == LoadFailure::TooShort);
    CHECK(game->session.resourcePoints == 1500);
}

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_NameUnknownVersion", "[io][save][staging]")
{
    overwrite(versionOffset, 1);
    const auto error = failure();
    CHECK(error.kind == LoadFailure::UnknownVersion);
    CHECK(error.detail.starts_with("version 1025 instead of 1090"));
}

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_SayThatSaveIsDamaged", "[io][save][staging]")
{
    overwrite(zoomOffset, 77);
    const auto error = failure();
    CHECK(error.kind == LoadFailure::Damaged);
    CHECK(error.detail == "zoom 77");
}

TEST_CASE_METHOD(QuickBattle, "SaveSlot_Should_NameBothValues_If_UnitCannotBeLoaded", "[io][save][staging]")
{
    game->session.units.front().movementPoints = 40;
    const auto saved = saveSlot(game.get(), 2, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().detail == "army 1, detachment 1, unit 1: movement points 40 instead of at most 20");
}

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_NameMissingDetachment", "[io][save][staging]")
{
    cards.front().key = 999;
    const auto error = failure();
    CHECK(error.kind == LoadFailure::ContentMissing);
    CHECK(error.detail.contains("123"));
}

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_NameMissingMap", "[io][save][staging]")
{
    std::filesystem::remove(root / "mpp/PLAIN.MPP");
    const auto error = failure();
    CHECK(error.kind == LoadFailure::ContentMissing);
    CHECK(error.detail.contains("PLAIN.MPP"));
}

TEST_CASE_METHOD(QuickBattle, "SaveSlot_Should_NamePlaceOfUnitThatCannotBeLoaded", "[io][save][staging]")
{
    game->session.units.at(1).id = game->session.units.front().id;
    const auto saved = saveSlot(game.get(), 2, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().detail.starts_with("army 2, detachment 1, unit 1: unit number 17 is used twice"));
}

TEST_CASE_METHOD(QuickBattle, "SaveSlot_Should_SayThatBattleIsBusy_If_SquadIsEmbarking", "[io][save][staging]")
{
    game->session.units.front().transferAction = 1;
    CHECK(saveSlot(game.get(), 2, "Battle").error().kind == SaveFailure::Busy);
}

TEST_CASE_METHOD(QuickBattle, "SaveSlot_Should_SayThatFolderIsNotWritable", "[io][save][staging]")
{
    const auto missing = (root / "missing").string();
    game->saves = missing.c_str();
    CHECK(saveSlot(game.get(), 2, "Battle").error().kind == SaveFailure::NotWritable);
}

TEST_CASE_METHOD(QuickBattle, "SaveSlot_Should_KeepOldSave_If_NewOneCannotBeLoaded", "[io][save][staging]")
{
    write("2.dat", "previous");
    game->session.units.at(1).id = game->session.units.front().id;
    CHECK(saveSlot(game.get(), 2, "Battle").error().kind == SaveFailure::NotLoadable);
    CHECK(read("2.dat") == "previous");
}

TEST_CASE_METHOD(BrokenSave, "LoadSlot_Should_SurviveDamagedBytes", "[io][save][staging]")
{
    const auto intact = read("2.dat");

    // Prime steps reach every kind of field without trying all bytes.
    for (size_t offset = 0; offset < intact.size(); offset += offset < battleOffset ? 211 : 3)
    {
        auto damaged = intact;
        damaged.at(offset) = static_cast<char>(UINT8_MAX - static_cast<uint8_t>(damaged.at(offset)));
        write("2.dat", damaged);
        const auto loaded = loadSlot(game.get(), 2);
        CHECK((loaded || !loaded.error().detail.empty()));
        endSession(game.get());
    }

    write("2.dat", intact);
    CHECK(loadSlot(game.get(), 2));
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_RestoreReviewedBattle", "[io][save][staging][roundtrip]")
{
    const int review = GENERATE(1, 2);
    game->session.review = review;
    game->session.turn = 2;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->session.review == review);
}

TEST_CASE_METHOD(QuickBattle, "SaveSlot_Should_RefuseBattleWithMissingCompany", "[io][save][staging]")
{
    game->session.armies.at(1).companies++;
    const auto saved = saveSlot(game.get(), 2, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
    CHECK_FALSE(std::filesystem::exists(root / "2.dat"));
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_ChooseFirstCompany_If_CurrentOneDoesNotExist", "[io][save][staging][roundtrip]")
{
    game->session.armies.front().roster.currentCompany = GENERATE(uint8_t{2}, uint8_t{9});
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    const auto saved = captureSave(*game, 1, "Battle");
    REQUIRE(saved);
    CHECK(saved->players.front().transform([](const auto & player) { return player.regiment.currentCompany; }) == 0);
}

namespace
{

struct DueAutosave : QuickBattle
{
    Battle & battle = *game->session.battle;
    const BattleView & view = *game->session.battleView;

    DueAutosave()
    {
        battle_announcements::listen(*game);
        game->options.autosave = 1;
        battle.movingBarrageCount = 1;
        battle.movingBarrages.front().stage = MovingBarrageStage::Expanding;
        game->events(battle_event::AutosaveDue{});
    }

    [[nodiscard]] bool isWritten() const
    {
        battle_announcements::writeDueAutosave(*game);
        return std::filesystem::exists(root / "0.dat");
    }
};

} // namespace

TEST_CASE_METHOD(DueAutosave, "Autosave_Should_WaitUntilMovingBarrageHasSettled", "[io][save][staging][autosave]")
{
    CHECK_FALSE(isWritten());
    battle.movingBarrageCount = 0;
    CHECK(isWritten());
    CHECK_FALSE(view.autosaveFailed);
}

TEST_CASE_METHOD(DueAutosave, "Autosave_Should_WaitForUnit_If_ItMovesWhenMovingBarrageSettles", "[io][save][staging][autosave]")
{
    battle.activity.move();
    battle.movingBarrageCount = 0;
    CHECK_FALSE(isWritten());
    CHECK_FALSE(view.autosaveFailed);
    battle.activity.rest();
    CHECK(isWritten());
    CHECK_FALSE(view.autosaveFailed);
}

TEST_CASE_METHOD(DueAutosave, "Autosave_Should_Fail_If_BattleIsStillBusyInNextPhase", "[io][save][staging][autosave]")
{
    game->events(battle_event::AutosaveDue{});
    CHECK(view.autosaveFailed);
}
