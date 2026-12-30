#include "fl/battle/region.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "support/battle_files.hpp"
#include "support/campaign_save.hpp"
#include "support/sprite_files.hpp"
#include "support/typeface.hpp"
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

TEST_CASE_METHOD(CampaignTurn, "HandleStrategicMapInput_Should_AnnounceCounterattack_If_OrksReachDefenders", "[campaign][turn]")
{
    using test_support::littleWord;
    test_support::Typeface font;
    game->font = Asset::borrow(font.file());
    const auto messages =
        littleWord(2) + littleWord(0x3f6) + littleWord(3) + "Ork" + littleWord(0x2720) + littleWord(10) + "%s attacks";
    write("globstr.res", test_support::BattleFiles::resources({{"Strings", messages}}));
    session.campaignTurn = 17;
    session.campaignRegiments.at(1).roster.region = 1;
    session.regions.at(1).enemy = {};
    auto & origin = session.regions.at(2);
    origin.neighbours = {1, -1};
    origin.mobileKind = 0x30;
    origin.garrisonCount = 0x82;
    DetachmentCard card{.key = 123, .count = 1};
    game->catalogue.detachmentCards = &card;
    game->catalogue.detachmentCardCount = 1;
    const save_io::SavedRosterCompany company{
        .company = {.detachments = 1, .detachmentSlotMask = 1},
        .detachments = {{.strength = 1, .live = {0x80, 0, 0}, .card = 123}},
    };
    origin.mobile = save_io::encode(save_io::SavedRegiment{
        .regiment = {.companies = 1, .companyMask = 1, .region = 2, .actions = 0x30},
        .companies = {company},
    });
    handleStrategicMapInput(game.get(), {.type = EventType::Key, .key = key_code::enter});
    REQUIRE(game->screen == Screen::StrategicMapAttack);
    CHECK(std::string_view{session.view.caption.data()} == "Ork attacks");
}

TEST_CASE_METHOD(Conquest, "FinishCampaignRegiment_Should_FreeOnlyDestroyedDetachments_If_Defending", "[campaign][turn]")
{
    session.battle.reset();
    session.viewer = 1;
    session.flags = session_flag::defence;
    const DetachmentCard destroyed{.key = 123, .count = 3};
    const DetachmentCard damaged{.key = 124, .count = 5};
    auto & defender = session.armies.at(1);
    defender.cards = {&destroyed, &damaged};
    defender.detachmentSlots = {2, 3};
    defender.roster.mask = 1;
    defender.roster.strength = {0, 4};
    defender.roster.live = {0, 0xf00000};
    auto & regiment = session.campaignRegiments.front();
    regiment.companies = 1;
    regiment.cards = defender.cards;
    regiment.detachmentSlots = defender.detachmentSlots;
    finishCampaignRegiment(&session);
    const auto saved = captureSave(*game, 1, "Campaign");
    REQUIRE(saved);
    const auto & campaign = saved->campaign;
    if (!campaign)
    {
        FAIL("Missing campaign");
        return;
    }

    const auto & company = campaign->regiments.front().companies.front();
    CHECK(company.company.detachmentSlotMask == 4);
    REQUIRE(company.detachments.size() == 1);
    CHECK(company.detachments.front().card == 124);
    CHECK(company.detachments.front().strength == 4);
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

TEST_CASE_METHOD(Conquest, "SettleRegion_Should_PreservePendingScenes_If_AConquestSceneIsAdded", "[campaign][conquest]")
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
