#include "fl/battle/army.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "support/tactical_save.hpp"
#include <catch2/catch_test_macros.hpp>

namespace
{

using test_support::TacticalSave;
constexpr auto firstDetachment = 64 + 64 + 34;
constexpr auto firstUnit = firstDetachment + 42;
constexpr auto unitId = 50;

} // namespace

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepUnitOrderRatherThanSortById", "[io][save][tactical]")
{
    const auto data = players();
    CHECK(data.substr(firstUnit + unitId, 1) + data.substr(firstUnit + 56 + unitId, 1) == "\x13\x07");
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_SkipDetachedUnitPayload", "[io][save][tactical]")
{
    first.detached = true;
    CHECK(players().at(firstUnit + unitId) == 7);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_GroupInterleavedUnitsByDetachment", "[io][save][tactical]")
{
    splitDetachments();
    first.detachment = 1;
    second.detachment = 0;
    CHECK(players().at(firstUnit + unitId) == 7);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_NotWritePlaceholdersForVacancies", "[io][save][tactical]")
{
    splitDetachments();
    session.armies.at(1).vacancies.front() = 1;
    CHECK(players().size() == firstDetachment + (2 * (42 + 56)));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepEmptyDetachmentBeforeSurvivors", "[io][save][tactical]")
{
    splitDetachments();
    first.detached = true;
    session.armies.at(1).detachmentFlags.front() = 0xc0U;
    CHECK(players().at(firstUnit + 42 + unitId) == 7);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_RejectEmptyDetachmentWithoutLossFlag", "[io][save][tactical]")
{
    first.detached = true;
    second.detached = true;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_UseDefenderExperience_If_CampaignOwnerIsSecondPlayer", "[io][save][tactical]")
{
    session.flags = 0;
    session.forceCount = 1;
    session.armies.front().companies = 1;
    session.scenes_seen = 3;
    session.difficulty = 75;
    session.viewer = 1;
    setOnlyHuman(session, 1);
    session.armies.at(1).roster.mask = 1;
    session.armies.at(1).roster.experience.front() = 2;
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    const auto data = read("0.dat");
    CHECK(data.at(data.size() - 24 - (2UZ * 56) - 42 + 20) == 2);
}
