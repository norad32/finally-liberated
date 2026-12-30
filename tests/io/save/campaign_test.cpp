#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/session.hpp"
#include "support/campaign_battle.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

using test_support::CampaignBattle;

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectInvalidRegionTableVersion", "[io][save][campaign]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regionVersion = 0; }, "regions or armies");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectThirdEnemyRegimentInRegion", "[io][save][campaign]")
{
    checkCampaignDamage(
        [](auto & campaign)
        {
            auto & region = campaign.regions.at(3);
            region.enemyCount = 3;
            region.enemies.resize(3);
        },
        "region 3:");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectStackedRegionWithoutSecondRegiment", "[io][save][campaign]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regions.at(3).enemyCount = 0x81; }, "region 3:");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectCampaignBattleWithoutEnemyRegiment", "[io][save][campaign]")
{
    checkDamage([](auto & battle) { battle.battle.region = 3; }, "enemy regiment");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectExtraObjectiveInCampaignBattle", "[io][save][campaign]")
{
    checkDamage([](auto & battle) { battle.objectives.emplace_back(); }, "number of objectives 1 instead of 0");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectNegativeResourcePointsInCampaign", "[io][save][campaign]")
{
    checkFailure(loadEdited([](auto & saved) { saved.saveSlotRecord.resourcePoints = -1; }), "progress");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectUnknownCampaignArmy", "[io][save][campaign]")
{
    checkFailure(loadEdited([](auto & saved) { saved.saveSlotRecord.armyType = -1; }), "progress");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectDefenceOfMissingRegion", "[io][save][campaign]")
{
    session.flags = session_flag::defence;
    checkFailure(loadEdited([](auto & saved) { saved.progress.targets.front() = map_limits::regionCount; }), "progress");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RestoreHumanRegimentAsDefender", "[io][save][campaign]")
{
    session.flags = GENERATE(session_flag::defence, session_flag::defence | 0x10U);
    session.campaignTurn = 9;
    session.viewer = session.currentPlayer = session.selected = 1;
    session.targets.front() = target;
    session.armies.front().human = false;
    session.armies.at(1).human = true;
    session.armies.front().armyType = army_type::ork;
    session.armies.at(1).armyType = army_type::imperial;
    reload();
    CHECK(session.viewer == 1);
    CHECK(session.armies.at(1).roster.region == 4);
    CHECK(session.armies.at(1).cards.front() == &cards.front());
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectExtraEnemyDetachmentBeyondDeployment", "[io][save][campaign]")
{
    checkDamage(
        [](auto & battle)
        {
            auto & company = battle.players.back().companies.front();
            company.company.detachments = 2;
            company.detachments.emplace_back();
        },
        "only 1 detachments can be deployed");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectMissingEnemyDetachmentFromDeployment", "[io][save][campaign]")
{
    checkCampaignDamage(
        [](auto & campaign)
        {
            auto & company = campaign.regions.at(target).enemies.front().companies.front();
            company.company.detachments = 2;
            company.company.detachmentSlotMask = 3;
            company.company.nextSerial = 3;
            company.detachments.emplace_back(company.detachments.front()).serial = 2;
        },
        "army 2: detachments 1 instead of 2");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectGarrisonInWrongCompany", "[io][save][campaign]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regions.at(target).enemies.front().regiment.companyMask = 2; },
                        "army 2, detachment 1: detachment 123 in detachment slot 1");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectGarrisonWithoutUsableDeploymentStrip", "[io][save][campaign]")
{
    checkCampaignDamage(
        [](auto & campaign)
        {
            auto & places = campaign.regions.at(target).enemies.front().regiment.places;
            places.front().front().y = -2;
        },
        "none of its detachments can be deployed");
}

namespace
{

struct OffMapVehicle : CampaignBattle
{
    save_io::roster_file::PlaceRecord place{.y = -2};

    OffMapVehicle()
    {
        cards.back() = cards.front();
        cards.back().key = 124;
        cards.back().count = 2;
        cards.back().unitTypes.at(1) = &type;
    }

    [[nodiscard]] auto loadOffMapVehicle() const
    {
        return loadEdited(
            [this](auto & saved)
            {
                auto & enemy = saved.campaign->regions.at(target).enemies.front();
                auto & roster = enemy.companies.front().detachments.front();
                roster.card = 124;
                roster.strength = 2;
                roster.live.front() = 0xc0;
                enemy.regiment.places.front().at(1) = place;
                auto & detachment = detachmentOf(*saved.battle, 1);
                detachment.detachment.card = 124;
                detachment.detachment.units = detachment.detachment.live.front() = 2;
                auto & unused = detachment.units.emplace_back(detachment.units.front()).unit;
                unused.id = 19;
                unused.x = unused.goalX = 0;
                unused.y = unused.goalY = -2;
            });
    }
};

} // namespace

TEST_CASE_METHOD(OffMapVehicle, "LoadSlot_Should_KeepEnemyInUnusedDeploymentPlaceOnFirstTurn", "[io][save][campaign]")
{
    REQUIRE(loadOffMapVehicle());
    REQUIRE(session.count == 3);
    CHECK(session.units.at(2).position.y == -2);
}

TEST_CASE_METHOD(OffMapVehicle, "LoadSlot_Should_RejectOffMapEnemyAfterFirstTurn", "[io][save][campaign]")
{
    session.turn = 2;
    checkFailure(loadOffMapVehicle(), "position 0, -2");
}

TEST_CASE_METHOD(OffMapVehicle, "LoadSlot_Should_RejectOffMapEnemyWithAssignedDeploymentPlace", "[io][save][campaign]")
{
    place = GENERATE(save_io::roster_file::PlaceRecord{.x = 1, .y = -2},
                     save_io::roster_file::PlaceRecord{.y = 10},
                     save_io::roster_file::PlaceRecord{.y = -2, .facing = 1});
    checkFailure(loadOffMapVehicle(), "position 0, -2");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_ExcludeMissingUnitFromDetachmentCost", "[io][save][campaign]")
{
    cards.back() = cards.front();
    cards.back().key = 124;
    cards.back().count = 2;
    cards.back().cost = 200;
    cards.back().unitTypes.at(1) = &type;
    const auto loaded = loadEdited(
        [](auto & saved)
        {
            auto & roster = saved.campaign->regiments.at(1).companies.front().detachments.front();
            roster.card = 124;
            roster.hasMissingUnits = 1;
            auto & detachment = detachmentOf(*saved.battle, 0).detachment;
            detachment.card = 124;
            detachment.units = 2;
        });
    REQUIRE(loaded);
    CHECK(session.armies.front().missingUnits.front() == 1);
    CHECK(session.armies.front().baseline.front() == 100);
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_KeepLastEnemySelectedAtCampaignDefeat", "[io][save][campaign]")
{
    session.currentPlayer = 1;
    session.battle->activity.handOver();
    const auto loaded = load(
        [](auto & battle)
        {
            battle.players.back().player.moraleScore = 0;
            battle.selection.selected = 19;
        });
    REQUIRE(loaded);
    CHECK(session.selected == 1);
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_ClearIncomingEnemySelectionBeforeItsPhase", "[io][save][campaign]")
{
    session.currentPlayer = 1;
    session.battle->activity.handOver();
    REQUIRE(load([](auto & battle) { battle.selection.selected = 19; }));
    CHECK(session.selected == 0);
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectComputerDetachmentInWrongSlot", "[io][save][campaign]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 1).detachment.detachmentSlot = 2; }, "detachment slot 2");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectComputerCardDifferentFromGarrison", "[io][save][campaign]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 1).detachment.card = 124; }, "detachment 124");
}

TEST_CASE_METHOD(CampaignBattle,
                 "CaptureSave_Should_RejectTruncatedCompanyWithOrWithoutOriginalRegiment",
                 "[io][save][campaign]")
{
    const bool imported = GENERATE(false, true);
    if (!imported)
    {
        session.campaignRegiments.front().source.clear();
    }
    session.campaignRegiments.front().originals.front().bytes.pop_back();
    const auto saved = captureSave(*game, 1, "Campaign");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RestoreCampaignBattle_If_DifficultyIsAny", "[io][save][campaign][roundtrip]")
{
    session.difficulty = GENERATE(75, 100, 150);
    const int difficulty = session.difficulty;
    reload();
    CHECK(session.difficulty == difficulty);
    CHECK(session.enemyRegion == target);
}

TEST_CASE_METHOD(CampaignBattle,
                 "LoadSlot_Should_RestoreCampaignBattle_If_OrderOfConquestsIsFree",
                 "[io][save][campaign][roundtrip]")
{
    const int campaignTurn = GENERATE(0, 3, 7);
    session.campaignTurn = static_cast<uint8_t>(campaignTurn);
    session.noCompanyCommander = true;
    reload();
    CHECK(std::cmp_equal(session.campaignTurn, campaignTurn));
    CHECK(session.noCompanyCommander);
    CHECK(session.campaignRegimentCount == 2);
    CHECK(session.campaignRegimentIndex == 1);
}

TEST_CASE_METHOD(CampaignBattle, "SaveSlot_Should_KeepEveryByteOfLoadedCampaign", "[io][save][campaign][roundtrip]")
{
    reload();
    REQUIRE(saveSlot(game.get(), 1, "Campaign"));
    endSession(game.get());
    REQUIRE(loadSlot(game.get(), 1));
    REQUIRE(saveSlot(game.get(), 3, "Campaign"));
    CHECK(read("3.dat") == read("1.dat"));
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectDifficultyOutsideCampaignLimits", "[io][save][campaign]")
{
    const int difficulty = GENERATE(0, 151);
    CAPTURE(difficulty);
    checkCampaignDamage([difficulty](auto & campaign) { campaign.difficulty = difficulty; }, "difficulty");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectRegimentCountOutsideCampaignLimits", "[io][save][campaign]")
{
    const size_t count = GENERATE(size_t{0}, game_limits::campaignRegimentSlots + 1);
    CAPTURE(count);
    checkCampaignDamage([count](auto & campaign) { campaign.regiments.resize(count); }, "regiments");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectMissingSelectedRegiment", "[io][save][campaign]")
{
    checkCampaignDamage([](auto & campaign) { campaign.selectedRegiment = 2; }, "selected regiment");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_IdentifyRegimentInUnknownRegion", "[io][save][campaign]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.back().regiment.region = 255; }, "regiment 2");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectRegionOutsideStrategicMap", "[io][save][campaign]")
{
    const bool horizontal = GENERATE(false, true);
    const int coordinate = GENERATE_COPY(-1, horizontal ? 1226 : 714);
    CAPTURE(horizontal, coordinate);
    checkCampaignDamage(
        [horizontal, coordinate](auto & campaign)
        {
            auto & region = campaign.regions.at(3).region;
            (horizontal ? region.x : region.y) = coordinate;
        },
        "region 3:");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectUnknownNeighbour", "[io][save][campaign]")
{
    const int8_t neighbour = GENERATE(-2, map_limits::regionCount);
    CAPTURE(neighbour);
    checkCampaignDamage([neighbour](auto & campaign) { campaign.regions.at(3).region.neighbours.back() = neighbour; },
                        "region 3:");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectObjectiveBeyondMapEdge", "[io][save][campaign]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regions.at(3).objectives.push_back({127, 128}); }, "region 3:");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectRegionMapWithPathComponents", "[io][save][campaign]")
{
    const std::string_view name = GENERATE("a/b.mpp", "a\\b.mpp", "a:b.mpp", "..a.mpp");
    CAPTURE(name);
    checkCampaignDamage(
        [name](auto & campaign)
        {
            auto & map = campaign.regions.at(3).region.map;
            map.fill(0);
            std::ranges::copy(name, map.begin());
        },
        "region 3:");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectEmptyMobileRegiment", "[io][save][campaign]")
{
    checkCampaignDamage(
        [](auto & campaign)
        {
            auto & region = campaign.regions.at(target);
            region.enemyCount = 0x82;
            region.enemies.push_back(campaign.regions.front().enemies.front());
        },
        "region 5:");
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectTooManyCompaniesInTransferList", "[io][save][campaign]")
{
    checkCampaignDamage([](auto & campaign) { campaign.transferList.resize(game_limits::transferListEntries + 1); },
                        "transfer list");
}

namespace
{

struct GuardedRegion : CampaignBattle
{
    GuardedRegion() : CampaignBattle{true} {}
};

// The player holds the region and an Ork regiment attacks it.
struct AttackedRegion : CampaignBattle
{
    AttackedRegion() : CampaignBattle{true, false} {}
};

} // namespace

TEST_CASE_METHOD(GuardedRegion, "LoadSlot_Should_SeparateSecondRegiment_If_RegionIsGuarded", "[io][save][campaign][roundtrip]")
{
    reload();
    const auto & region = session.regions.at(target);
    CHECK(!region.mobile.empty());
    CHECK(region.mobileKind == guard);
}

TEST_CASE_METHOD(AttackedRegion,
                 "LoadSlot_Should_RestoreBattle_If_OnlyAttackerStandsInRegion",
                 "[io][save][campaign][roundtrip]")
{
    reload();
    CHECK(session.enemyRegion == target);
    CHECK(session.regions.at(target).enemy.detachmentCount == 1);
}
