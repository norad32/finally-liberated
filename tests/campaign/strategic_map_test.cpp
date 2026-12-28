#include "fl/battle/region.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/regiment_record.hpp"
#include "support/campaign_save.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <new>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

// Version-1090 campaign header fields, observed through the following battle's autosave.
constexpr size_t resourcePointsOffset = 36;
constexpr size_t requestedScenesOffset = 52;
constexpr size_t unlocksOffset = 56;
constexpr size_t campaignTurnOffset = 2061;

struct CampaignTurn : test_support::CampaignSave
{
    CampaignTurn()
    {
        session.battle.reset();
        session.strategicMap.reset(new (std::nothrow) StrategicMap{});
        REQUIRE(session.strategicMap);
        constexpr size_t pixels = size_t{1226} * 714;
        REQUIRE(session.strategicMap->base.allocate(pixels));
        session.strategicMap->work.allocate(pixels + 2);
        REQUIRE(session.strategicMap->work);
        session.campaignTurn = 2;
        session.campaignRegimentCount = 2;
        session.campaignRegiments.front().companies = 1;
        session.campaignRegiments.front().roster.mask = 1;
        session.resourcePoints = 100;
        session.regions.front().income = 15;
        session.regions.front().text = {'h', 'o', 'm', 'e'};
        std::filesystem::create_directory(root / "txt");
        write("txt/home", "Friendly territory");
        session.regions.at(1).income = 30;
        session.regions.at(1).enemy.companies = 1;
        session.regions.at(1).garrisonCount = 1;
        game->screen = Screen::StrategicMapTurn;
    }

    [[nodiscard]] std::string afterPrompt(int key) const
    {
        handleStrategicMapInput(game.get(), {.type = EventType::Key, .key = key});
        // Start the next counterattack with the first regiment's action spent.
        session.strategicMap.reset();
        session.enemyRegion = 1;
        session.campaignRegiments.front().actions = 0;
        session.battle = std::make_unique<Battle>();
        session.battle->noSelection = true;
        return autosave();
    }
};

struct Conquest : test_support::CampaignSave
{
    std::array<uint8_t, regiment_record::bytes> garrison{};
    Region & region = session.regions.at(1);

    Conquest()
    {
        session.enemyRegion = 1;
        region.garrisonData.assign(garrison.begin(), garrison.end());
        region.garrisonCount = 1;
        region.enemy.companies = 1;
    }
};

} // namespace

TEST_CASE_METHOD(CampaignTurn, "HandleStrategicMapInput_Should_CollectIncomeOnlyFromFriendlyRegions", "[campaign][turn]")
{
    CHECK(afterPrompt(key_code::enter).substr(resourcePointsOffset, 4) == "\x73\0\0\0"sv);
}

TEST_CASE_METHOD(CampaignTurn, "HandleStrategicMapInput_Should_AdvanceCampaignTurn_If_TurnIsConfirmed", "[campaign][turn]")
{
    CHECK(afterPrompt(key_code::enter).at(campaignTurnOffset) == 3);
}

TEST_CASE_METHOD(CampaignTurn, "HandleStrategicMapInput_Should_WithholdIncome_If_TurnIsCancelled", "[campaign][turn]")
{
    CHECK(afterPrompt(key_code::escape).substr(resourcePointsOffset, 4) == "\x64\0\0\0"sv);
}

TEST_CASE_METHOD(CampaignTurn,
                 "HandleStrategicMapInput_Should_KeepCampaignTurn_If_IncomeWouldOverdrawResourcePoints",
                 "[campaign][turn]")
{
    session.resourcePoints = 10;
    session.regions.front().income = -11;
    CHECK(afterPrompt(key_code::enter).at(campaignTurnOffset) == 2);
}

TEST_CASE_METHOD(Conquest, "SettleRegion_Should_UnlockAwardedImperialCard", "[campaign][conquest]")
{
    region.rewardCount = 1;
    region.rewards.front() = 11017;
    REQUIRE(settleRegion(game.get()));
    CHECK(autosave().at(unlocksOffset + 17) == 1);
}

TEST_CASE_METHOD(Conquest, "SettleRegion_Should_PreservePendingScenesWhenAddingConquestScene", "[campaign][conquest]")
{
    session.scenes_requested = 4;
    region.scenes = 16;
    REQUIRE(settleRegion(game.get()));
    CHECK(autosave().substr(requestedScenesOffset, 4) == "\x14\0\0\0"sv);
}

TEST_CASE_METHOD(Conquest, "SettleRegion_Should_RejectUnknownRewardCard", "[campaign][conquest]")
{
    region.rewardCount = 1;
    region.rewards.front() = 12000;
    CHECK_FALSE(settleRegion(game.get()));
}
