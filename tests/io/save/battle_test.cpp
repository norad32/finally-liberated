#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <string_view>
#include <utility>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::EditedBattle;

struct QuickBattleSave : test_support::BattleSave
{
    Session & session = game->session;
    Battle & battle = *session.battle;

    QuickBattleSave()
    {
        session.armyType = army_type::imperial;
        session.armies.front().armyType = army_type::imperial;
        session.armies.at(1).armyType = army_type::ork;
    }
};

} // namespace

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_BlockAutosaveOutsideBattleTurns", "[io][save][battle]")
{
    session.turn = GENERATE(0, 4097);
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_RejectManualSaveOfUnknownArmy", "[io][save][battle]")
{
    session.armyType = -1;
    CHECK_FALSE(isAllowed(1));
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_AllowManualSaveForOrkArmy", "[io][save][battle]")
{
    session.armyType = army_type::ork;
    CHECK(isAllowed(1));
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_RejectSaveFromMainMenu", "[io][save][battle]")
{
    endSession(game.get());
    const auto saved = saveSlot(game.get(), 1, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Unsupported);
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_BlockAutosaveDuringBlastOutsideReview", "[io][save][battle]")
{
    battle.blastCount = 1;
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_AllowAutosaveBeforeRoutedUnitsMove", "[io][save][battle]")
{
    battle.activity.moveRoutedUnits();
    CHECK(isAllowed());
}

TEST_CASE_METHOD(EditedBattle, "SaveSlot_Should_RejectManualSaveOfAlliedArmies", "[io][save][battle]")
{
    game->session.armies.front().armyType = army_type::imperial;
    const auto saved = saveSlot(game.get(), 1, "Allies");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Unsupported);
}

TEST_CASE_METHOD(EditedBattle, "CaptureSave_Should_RejectSpreadingBarrage", "[io][save][battle]")
{
    auto & battle = *game->session.battle;
    battle.movingBarrageCount = 1;
    battle.movingBarrages.front().stage = MovingBarrageStage::Expanding;
    const auto saved = captureSave(*game, 0, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectExtraBuildingOnEmptyMap", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.buildings.emplace_back(); }, "buildings");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectBattleWithoutSurvivors", "[io][save][battle]")
{
    for (auto & unit : game->session.allUnits())
    {
        unit.detached = true;
        game->session.armies.at(unit.armyIndex).detachmentFlags.front() = detachment_flag::empty;
    }
    checkFailure(load(), "no units are left");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectMovingBarrageActivityWithoutBarrages", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.activity = std::to_underlying(BattleActivity::MovingBarrages); },
                "moving barrages");
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_RejectUnrecordedLoss", "[io][save][battle]")
{
    battle.lossCount = 1;
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_RejectAutosaveDuringShot", "[io][save][battle]")
{
    battle.shotCount = 1;
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_RejectAutosaveDuringPush", "[io][save][battle]")
{
    battle.pushCount = 1;
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_SayThatActionIsRunning_If_MovingBarrageIsSpreading", "[io][save][battle]")
{
    battle.movingBarrageCount = 1;
    battle.movingBarrages.front().stage = MovingBarrageStage::Expanding;
    const auto saved = saveSlot(game.get(), 1, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Busy);
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_AllowReviewAutosaveDuringBlast", "[io][save][battle]")
{
    battle.blastCount = 1;
    session.review = 1;
    CHECK(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_BlockManualReviewSaveDuringBlast", "[io][save][battle]")
{
    battle.blastCount = 1;
    session.review = 1;
    CHECK_FALSE(isAllowed(1));
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_AllowAutosaveDuringPhaseEffects", "[io][save][battle]")
{
    battle.activity.activateMovingBarrages(false);
    CHECK(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_BlockManualSaveDuringHandover", "[io][save][battle]")
{
    battle.activity.handOver();
    CHECK_FALSE(isAllowed(1));
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_RejectAutosaveInCloseCombat", "[io][save][battle]")
{
    battle.activity.fight();
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_AllowExtraReviewTurnInOpeningBattle", "[io][save][battle]")
{
    session.flags = session_flag::opening;
    session.difficulty = 75;
    session.turn = 16;
    session.review = 1;
    CHECK(isAllowed());
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_PreservePreviousSaveSlot_If_MovingBarrageIsExpanding", "[io][save][battle]")
{
    write("0.dat", "previous");
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    battle.movingBarrageCount = 1;
    battle.movingBarrages.front() = {.weapon = &pulsa, .stage = MovingBarrageStage::Expanding};
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(QuickBattleSave, "SaveSlot_Should_PlaceMovingBarrageWeaponImmediatelyBeforeLossCount", "[io][save][battle]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    battle.movingBarrageCount = 1;
    battle.movingBarrages.front() = {
        .weapon = &pulsa,
        .radius = 2,
        .direction = 6,
        .marked = true,
        .stage = MovingBarrageStage::Dormant,
    };
    REQUIRE(store());
    CHECK(read("0.dat").ends_with("\x1c\x04\0\0\0\0"sv));
}
