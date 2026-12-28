#include "fl/battle/army.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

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
