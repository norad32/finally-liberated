#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle_view/announcements.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include "support/battle_files.hpp"
#include "support/campaign_save.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <utility>

namespace
{

struct StagedSave : test_support::CampaignSave
{
    // A partial region with an enemy choice but no valid enemy regiment.
    std::array<uint8_t, 96> prefix{};

    StagedSave()
    {
        session.regions.front().prefix = {.p = prefix.data(), .left = prefix.size()};
        session.regions.front().retainedCount = 1;
    }
};

struct QuickBattle : test_support::BattleFiles
{
    // Version 1090: two human rosters with one company and one detachment each.
    static constexpr size_t battleOffset = 10815;
    static constexpr size_t zoomOffset = battleOffset + 40;

    UnitType type{.key = 1, .price = 100, .flags = 0x20U, .speed = 10};
    UnitType aircraft{.key = 2, .type = 2, .price = 100, .flags = unit_type_flag::aircraft | unit_type_flag::strikeCraft};
    std::array<DetachmentCard, 2> cards{
        DetachmentCard{.key = 123, .experience = 1, .price = 100, .count = 1, .unitTypes = {&type}},
        DetachmentCard{.key = 124, .experience = 1, .price = 100, .count = 1, .unitTypes = {&aircraft}},
    };
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    QuickBattle()
    {
        REQUIRE(game);
        game->root = root.c_str();
        game->saves = root.c_str();
        game->catalog.detachmentCards = cards.data();
        game->catalog.detachmentCardCount = cards.size();
        auto & session = game->session;
        session.flags = session_flag::quickBattle;
        session.armies.at(1).human = true;
        session.scenario = 0x1100;
        session.quick_map = {'P', 'L', 'A', 'I', 'N', '.', 'M', 'P', 'P'};
        session.side = faction_id::imperial;
        session.armies.front().faction = faction_id::ork;
        session.armies.at(1).faction = faction_id::imperial;
        session.enemyRegion = 1;
        session.round = 1;
        session.zoom = 8;
        session.battle = std::make_unique<Battle>();
        session.armies.front().companies = 1;
        session.armies.at(1).companies = 1;
        session.armies.front().cards.front() = &cards.front();
        session.armies.at(1).cards.front() = &cards.front();
        session.armies.front().slots.front() = 1;
        session.armies.at(1).slots.front() = 1;
        session.armies.front().points = session.armies.at(1).points = 100;
        session.count = 2;

        for (int side = 0; side < 2; side++)
        {
            session.armies.at(side).roster.mask = 1;
            session.armies.at(side).roster.serial.front() = 1;
            session.armies.at(side).baseline.front() = 100;
            auto & unit = session.units.at(side);
            unit.unitType = &type;
            unit.flags = 3; // Both players see both vehicles on the open map.
            unit.side = side;
            unit.id = UnitId{static_cast<uint32_t>(17 + side)};
            unit.position = {.x = 35, .y = side == 0 ? 60 : 10, .facing = 16};
            unit.route.goal = unit.position;
            unit.movement = 10;
        }
    }

    void addActiveStrike()
    {
        auto & session = game->session;
        session.armies.front().cards.at(1) = &cards.back();
        session.armies.front().slots.at(1) = 2;
        session.armies.front().roster.serial.at(1) = 2;
        session.armies.front().baseline.at(1) = 100;
        session.armies.front().detachmentFlags.at(1) = 0x200000U;
        session.armies.front().points = 200;
        session.count = 3;
        auto & flight = session.units.at(2);
        flight.unitType = &aircraft;
        flight.detachment = 1;
        flight.flags = unit_flag::aircraft | 0x400000U;
        flight.id = UnitId{23};
        flight.position = {.x = 12, .y = 40, .facing = 18};
        flight.route.goal = flight.position;
        flight.altitude = 256;
        session.selected = 2;
        session.battle->priorSelection = 0;
        session.battle->strikeUsed = true;
        session.battle->sortie = &flight;
    }

    void saveAndExit() const
    {
        REQUIRE(saveSlot(game.get(), 2, "Battle"));
        endSession(game.get());
        handleInput(game.get(), {.type = EventType::KeyboardFocus, .key = 1});
    }

    [[nodiscard]] std::string resave() const
    {
        REQUIRE(saveSlot(game.get(), 1, "Battle"));
        return read("1.dat");
    }
};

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
    game->session.units.front().movement = 0;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK_FALSE(game->session.battle->noSelection);
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_ForgetSelection_If_BattleIsRunning", "[io][save][staging]")
{
    game->session.units.front().movement = 0;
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
        session.viewer = session.turn = 1;
        session.selected = 1;
        session.armies.front().budget = 1000;
        session.armies.front().detachmentFlags.front() = 0x80U;
    }
};

} // namespace

TEST_CASE_METHOD(SecondPlayer, "LoadSlot_Should_RetainSave_If_AiPlaysFirst", "[io][save][staging][roundtrip]")
{
    saveAndExit();
    const auto original = read("2.dat");
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(std::ranges::equal(resave(), original));
}

TEST_CASE_METHOD(SecondPlayer, "LoadSlot_Should_ReturnControlToSecondPlayer_If_AiPlaysFirst", "[io][save][staging]")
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

// Two humans on different teams, each with an AI ally.
struct FourArmies : QuickBattle
{
    FourArmies()
    {
        auto & session = game->session;
        session.armyCount = 4;

        for (int side = 2; side < 4; side++)
        {
            auto & army = session.armies.at(side);
            army = {.points = 100, .budget = 1000, .faction = session.armies.at(side - 2).faction, .companies = 1};
            army.cards.front() = &cards.front();
            army.slots.front() = 1;
            army.baseline.front() = 100;
            army.detachmentFlags.front() = 0x80U;
            auto & unit = session.units.at(side) = session.units.at(side - 2);
            unit.side = side;
            unit.id = UnitId{static_cast<uint32_t>(17 + side)};
            unit.position.x = unit.route.goal.x = 50;
            unit.movement = 0;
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

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_AllowResavingAnActiveAirStrike", "[io][save][staging][aircraft]")
{
    addActiveStrike();
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(saveSlot(game.get(), 1, "Flight"));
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
    // Autosave still works without the sprites needed for manual save preflight.
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    const auto before = read("0.dat");
    REQUIRE(before.at(zoomOffset) == 4);
    REQUIRE(std::filesystem::remove(root / "set.muk"));
    REQUIRE_FALSE(loadSlot(game.get(), 2));
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    const auto after = read("0.dat");
    CHECK(std::ranges::equal(after, before));
}

TEST_CASE_METHOD(QuickBattle, "LoadSlot_Should_HandControlToSecondPlayerAfterTimedPrompt", "[io][save][staging]")
{
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    battle_announcements::listen(*game);
    endPlayerTurn(*game);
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

TEST_CASE_METHOD(StagedSave, "LoadSlot_Should_KeepMenuBudget_If_CompleteHeaderHasNoBody", "[io][save][staging]")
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
    game->rng.observe = [](const char * site, uint32_t, uint32_t, int) { events += site; };
    REQUIRE_FALSE(saveSlot(game.get(), 1, "Campaign"));
    CHECK(events == "temporary_save:1");
}

TEST_CASE_METHOD(StagedSave, "LoadSlot_Should_ExposeEnemyDrawDuringActualLoad", "[io][save][staging]")
{
    write("1.dat", autosave());
    static std::string events;
    events.clear();
    game->rng.observe = [](const char * site, uint32_t, uint32_t, int) { events += site; };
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
                 "LoadSlot_Should_LetVehicleStand_If_ItRanOutOfMovementWhileTurning",
                 "[io][save][staging][roundtrip]")
{
    unit.position.facing = board::withHeading(board::advancing, 3);
    unit.movement = 0;
    checkStanding(reload());
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_LetVehicleStand_If_ItWasTurning", "[io][save][staging][roundtrip]")
{
    unit.position.facing = board::withHeading(board::advancing, 3);
    unit.route.active = unit.route.rotating = true;
    unit.route.heading = 1;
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

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_FinishDetachment_If_ItWasLostInItsOwnTurn", "[io][save][staging][roundtrip]")
{
    auto & session = game->session;
    auto & army = session.armies.front();
    army.cards.at(1) = &cards.front();
    army.slots.at(1) = 2;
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
    CHECK((game->session.armies.front().detachmentFlags.front() & detachment_flag::spent) != 0U);
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_SelectOwnUnit_If_EnemyUnitWasSelected", "[io][save][staging][roundtrip]")
{
    game->session.selected = 1;
    static_cast<void>(reload());
    CHECK(game->session.units.at(game->session.selected).side == game->session.viewer);
}

TEST_CASE_METHOD(Interrupted, "LoadSlot_Should_LoadBattle_If_FirstArmyIsLost", "[io][save][staging][roundtrip]")
{
    auto & session = game->session;
    unit.detached = true;
    unit.flags |= unit_flag::destroyed;
    session.armies.front().detachmentFlags.front() = detachment_flag::empty;
    session.armies.front().points = 0;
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

    [[nodiscard]] LoadError failure(int slot = 2) const
    {
        const auto loaded = loadSlot(game.get(), slot);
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
    CHECK(failure().kind == LoadFailure::Damaged);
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

TEST_CASE_METHOD(QuickBattle, "SaveSlot_Should_SayThatBattleIsBusy_If_SquadIsBoarding", "[io][save][staging]")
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
    game->session.armies.front().points = 5000;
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
