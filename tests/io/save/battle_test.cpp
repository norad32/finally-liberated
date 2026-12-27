#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct QuickSave : test_support::BattleSave
{
    Session & session = game->session;
    Battle & battle = *session.battle;

    QuickSave()
    {
        session.side = faction_id::imperial;
        session.armies.front().faction = faction_id::imperial;
        session.armies.at(1).faction = faction_id::ork;
    }
};

} // namespace

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_RejectUnrecordedLoss", "[io][save][battle]")
{
    battle.fallen_count = 1;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_RejectAutosaveDuringShot", "[io][save][battle]")
{
    battle.shot_count = 1;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_RejectAutosaveDuringPush", "[io][save][battle]")
{
    battle.push_count = 1;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_AllowReviewAutosaveDuringBlast", "[io][save][battle]")
{
    battle.blast_count = 1;
    session.review = 1;
    CHECK(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_BlockManualReviewSaveDuringBlast", "[io][save][battle]")
{
    battle.blast_count = 1;
    session.review = 1;
    CHECK_FALSE(saveSlot(game.get(), 1, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_AllowAutosaveDuringTurnEffects", "[io][save][battle]")
{
    battle.phase.activateFields(false);
    CHECK(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_BlockManualSaveDuringHandover", "[io][save][battle]")
{
    battle.phase.handOver();
    CHECK_FALSE(saveSlot(game.get(), 1, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_RejectAutosaveInCloseCombat", "[io][save][battle]")
{
    battle.phase.fight();
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_AllowExtraReviewRoundInOpeningBattle", "[io][save][battle]")
{
    session.flags = match_flag::opening;
    session.difficulty = 75;
    session.round = 16;
    session.review = 1;
    CHECK(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_PreservePreviousSlot_If_FieldIsExpanding", "[io][save][battle]")
{
    write("0.dat", "previous");
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    battle.pulse_count = 1;
    battle.pulses.front() = {.weapon = &pulsa, .phase = PulsePhase::Expanding};
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(QuickSave, "SaveSlot_Should_PlaceFieldWeaponImmediatelyBeforeCasualtyCount", "[io][save][battle]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    battle.pulse_count = 1;
    battle.pulses.front() = {.weapon = &pulsa, .radius = 2, .direction = 6, .marked = true, .phase = PulsePhase::Dormant};
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat").ends_with("\x1c\x04\0\0\0\0"sv));
}
