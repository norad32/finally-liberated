#include "fl/game.hpp"
#include "support/campaign_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct OffensiveSave : test_support::CampaignSave
{
    OffensiveSave()
    {
        session.stage = 4;
        session.force_count = 2;
        session.force_index = 1;
        session.forces.front().name.front() = 'A';
        session.forces.front().actions = 1;
        session.forces.at(1).name.front() = 'B';
        session.regions.front().retained_count = 1;
    }
};

} // namespace

TEST_CASE_METHOD(OffensiveSave, "SaveSlot_Should_KeepRegimentOrder_If_SecondForceAttacks", "[io][save][campaign]")
{
    const auto data = autosave();
    // After 40 empty region records and the force count.
    CHECK(data.substr(2383, 1) + data.substr(2383 + 4130, 1) == "AB");
}

TEST_CASE_METHOD(OffensiveSave, "SaveSlot_Should_RecordSelectedForceAfterLooseReserves", "[io][save][campaign]")
{
    session.reserve_detachments.count = 1;
    session.reserve_detachments.records.front().back() = 'Z';
    const auto data = autosave();
    // The two empty tactical players and battle framing occupy the last 206 bytes.
    CHECK(data.substr(data.size() - 211, 5) == "Z\x01\0\0\0"sv);
}

TEST_CASE_METHOD(OffensiveSave, "SaveSlot_Should_RejectAttack_If_SelectedRegimentStillHasAction", "[io][save][campaign]")
{
    session.forces.at(1).actions = 1;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(OffensiveSave, "SaveSlot_Should_RejectThirdForceBeforeReinforcement", "[io][save][campaign]")
{
    session.force_count = 3;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(OffensiveSave, "SaveSlot_Should_IncludeThirdForce_If_ReinforcementArrived", "[io][save][campaign]")
{
    session.stage = 5;
    session.force_count = 3;
    CHECK(autosave().substr(2379, 4) == "\x03\0\0\0"sv);
}

TEST_CASE_METHOD(OffensiveSave, "SaveSlot_Should_RejectTwoForces_If_ReinforcementIsDue", "[io][save][campaign]")
{
    session.stage = 5;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(OffensiveSave,
                 "SaveSlot_Should_RejectFortressAttack_If_MobileGuardIsMissingAtStageNine",
                 "[io][save][campaign]")
{
    session.stage = 9;
    session.enemy_region = 35;
    session.force_count = 3;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(OffensiveSave, "SaveSlot_Should_AllowFortressAttack_If_GuardIsGoneAtStageTen", "[io][save][campaign]")
{
    session.stage = 10;
    session.enemy_region = 35;
    session.force_count = 3;
    CHECK(saveSlot(game.get(), 0, "Battle"));
}
