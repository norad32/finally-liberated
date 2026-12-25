#include "fl/game.hpp"
#include "fl/session.hpp"
#include "support/campaign_save.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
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
        session.regions.front().retained_count = 1;
    }
};

} // namespace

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
