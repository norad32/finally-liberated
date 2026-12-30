#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include "support/campaign_battle.hpp"
#include "support/edited_battle.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::EditedBattle;

struct PresetBattle : test_support::CampaignBattle
{
    std::array<DetachmentCard, 5> catalogue{};

    explicit PresetBattle(bool opening = false)
    {
        session.flags = opening ? session_flag::opening : session_flag::tutorial;
        session.difficulty = 50;
        session.campaignRegimentCount = session.campaignRegimentIndex = 0;
        session.enemyRegion = opening ? 0 : 39;
        std::swap(session.regions.at(target), session.regions.at(session.enemyRegion));
        const std::string name = opening ? "INTRO1.MPP" : "B_ARID1.MPP";
        auto & map = session.regions.at(session.enemyRegion).map;
        map.fill(0);
        std::ranges::copy(name, map.begin());
        write("mpp/" + name, read("mpp/PLAIN.MPP"));

        catalogue.fill(cards.front());
        game->catalogue.detachmentCards = catalogue.data();
        game->catalogue.detachmentCardCount = catalogue.size();
        session.armies.front().source.clear();

        // The Tutorial leaves the second detachment slot vacant.
        constexpr std::array keys{11150, 11148, 11138, 11136};
        const int count = opening ? 4 : 3;
        for (int index = 0; index < count; index++)
        {
            const int cardIndex = !opening && (index > 0) ? index + 1 : index;
            auto & card = catalogue.at(cardIndex);
            card.key = keys.at(cardIndex);
            placeDetachment(0, index, cardIndex + 1, card);
            placeDetachment(1, index, index + 1, catalogue.back());
        }
        fillGarrison(count);
    }

    void placeDetachment(int armyIndex, int index, int detachmentSlot, const DetachmentCard & card)
    {
        auto & army = session.armies.at(armyIndex);
        army.cards.at(index) = &card;
        army.detachmentSlots.at(index) = detachmentSlot;
        army.baseline.at(index) = 100;

        if (index != 0)
        {
            auto & unit = session.units.at(session.count++);
            unit = session.units.at(armyIndex);
            unit.id = UnitId{static_cast<uint32_t>(20 + session.count)};
            unit.detachment = index;
            unit.position.x = unit.route.goal.x = 35 + index;
        }
    }

    void fillGarrison(int count)
    {
        auto & garrison = session.regions.at(session.enemyRegion).garrisonData;
        Reader reader = readerOf(garrison);
        auto regiment = save_io::decode<save_io::SavedRegiment>(reader);
        REQUIRE(regiment);
        auto & company = regiment->companies.at(0);
        company.company.detachments = count;
        company.company.nextSerial = count + 1;
        company.company.detachmentSlotMask = (1U << count) - 1;
        for (int i = 1; i < count; i++)
        {
            company.detachments.emplace_back(company.detachments.front()).serial = i + 1;
        }
        garrison = save_io::encode(*regiment);
    }
};

struct OpeningBattle : PresetBattle
{
    OpeningBattle() : PresetBattle{true} {}

    void launch(int altitude)
    {
        catalogue.front().unitTypes.front() = &flyer;
        auto & craft = session.units.front();
        craft.unitType = &flyer;
        craft.flags |= unit_flag::flyer | unit_flag::strikeCraft;
        craft.movementPoints = 0;
        craft.altitude = altitude;
    }
};

struct PresetSave : test_support::BattleSave
{
    Session & session = game->session;

    PresetSave()
    {
        game->root = root.c_str();
        session.armyType = army_type::imperial;
        session.flags = session_flag::tutorial;
        session.difficulty = 50;
        session.regions.front().garrisonCount = 1;
        session.regions.front().garrisonData = save_io::encode(save_io::SavedRegiment{});
    }

    [[nodiscard]] std::string saved() const
    {
        REQUIRE(store());
        return read("0.dat");
    }

    // Whether the options are accepted. The regiments that follow are empty, so no save loads completely.
    [[nodiscard]] bool reachesEnemyDraw(const std::string & data) const
    {
        write("1.dat", data);
        static bool observed;
        observed = false;
        game->random.observe = [](const char * site, uint32_t, uint32_t, int)
        { observed = observed || (std::string_view{site} == "load_region:1"); };
        REQUIRE_FALSE(loadSlot(game.get(), 1));
        game->random.observe = nullptr;
        return observed;
    }
};

} // namespace

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RestoreTutorialWithGapInDetachmentSlots", "[io][save][session]")
{
    reload();
    CHECK(session.enemyRegion == 39);
    CHECK(session.armies.front().detachmentSlots.at(1) == 3);
    CHECK(session.armies.front().detachmentSlots.at(2) == 4);
}

TEST_CASE_METHOD(OpeningBattle, "LoadSlot_Should_RestoreAllFourOpeningDetachments", "[io][save][session]")
{
    reload();
    CHECK(session.enemyRegion == 0);
    REQUIRE(session.armies.front().cards.at(3));
    CHECK(session.armies.front().cards.at(3)->key == 11136);
}

TEST_CASE_METHOD(OpeningBattle, "LoadSlot_Should_RestoreStrikeCraftBelowCruiseInOpeningBattle", "[io][save][session]")
{
    launch(240);
    reload();
    CHECK(session.units.front().altitude == 240);
}

TEST_CASE_METHOD(OpeningBattle, "LoadSlot_Should_RejectStrikeCraftAtCruiseInOpeningBattle", "[io][save][session]")
{
    launch(board::cruiseAltitude);
    checkFailure(load(), "altitude 256 at 35, 60");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectOrkPlayerInTutorial", "[io][save][session]")
{
    session.armyType = army_type::ork;
    checkFailure(load(), "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectTutorialWithUnknownRegionVersion", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regionVersion = 0; }, "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectTutorialWithInconsistentCompanyMask", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.front().regiment.companyMask = 3; }, "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectTutorialWithCampaignDefenceFlag", "[io][save][session]")
{
    session.flags |= session_flag::defence;
    checkFailure(load(), "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectDifferentTutorialMapInProgress", "[io][save][session]")
{
    checkFailure(loadEdited([](auto & saved) { saved.progress.map.at(4) = 'X'; }), "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectDifferentTutorialScenario", "[io][save][session]")
{
    checkFailure(loadEdited([](auto & saved) { saved.saveSlotRecord.scenario++; }), "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectNonTutorialBattleRegion", "[io][save][session]")
{
    checkDamage([](auto & battle) { battle.battle.region = 0; }, "region 0 instead of 39");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectTutorialCardWithoutCost", "[io][save][session]")
{
    catalogue.front().cost = 0;
    checkFailure(load(), "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectTutorialRegimentInWrongRegion", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.front().regiment.region = 0; }, "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectExtraTutorialRegiment", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.emplace_back(); }, "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectUnknownSelectedTutorialRegiment", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.selectedRegiment = 1; }, "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectMissingTutorialCompany", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.front() = {}; }, "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectTutorialCompanyInAnotherSlot", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.front().regiment.companyMask = 2; }, "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectChangedTutorialDetachment", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.front().companies.front().detachments.back().card = 123; },
                        "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectRearrangedTutorialDetachmentSlots", "[io][save][session]")
{
    checkCampaignDamage([](auto & campaign) { campaign.regiments.front().companies.front().company.detachmentSlotMask = 7; },
                        "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectUnderstrengthTutorialDetachment", "[io][save][session]")
{
    checkCampaignDamage(
        [](auto & campaign)
        {
            auto & detachment = campaign.regiments.front().companies.front().detachments.back();
            detachment.strength = 0;
            detachment.live = {};
        },
        "preset battle");
}

TEST_CASE_METHOD(PresetBattle, "LoadSlot_Should_RejectMissingTacticalDetachmentInTutorial", "[io][save][session]")
{
    checkDamage(
        [](auto & battle)
        {
            auto & company = battle.players.front().companies.front();
            company.company.detachments--;
            company.detachments.pop_back();
        },
        "detachments 2 instead of 3");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnknownQuickBattleArmy", "[io][save][session]")
{
    checkFailure(loadEdited([](auto & saved) { saved.saveSlotRecord.armyType = -1; }), "army type -1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectQuickBattleMarkedAsTutorial", "[io][save][session]")
{
    checkFailure(loadEdited([](auto & saved) { saved.saveSlotRecord.flags |= session_flag::tutorial; }), "flags");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectMapNameWithoutRoomForTerminator", "[io][save][session]")
{
    const std::string path = "mpp\\" + std::string(record_size::mapPathBytes - 4, 'A') + ".MPP";
    checkFailure(loadEdited([&path](auto & saved) { std::ranges::copy(path, saved.progress.map.begin()); }), path);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectInvalidQuickBattleScenario", "[io][save][session]")
{
    const uint32_t scenario = GENERATE(0x0100U, 0x5000U, 0x1101U, 0x1000U, 0x1500U);
    CAPTURE(scenario);
    const auto loaded = loadEdited([scenario](auto & saved) { saved.saveSlotRecord.scenario = scenario; });
    checkFailure(loaded, "scenario");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectResourcePointsOutsideQuickBattleLimits", "[io][save][session]")
{
    const int resourcePoints = GENERATE(-1, 8001);
    CAPTURE(resourcePoints);
    const auto loaded = loadEdited([resourcePoints](auto & saved) { saved.saveSlotRecord.resourcePoints = resourcePoints; });
    checkFailure(loaded, "resource points");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectInvalidQuickBattleMapNames", "[io][save][session]")
{
    const std::string_view name = GENERATE("PLAIN.MPP", "mpp\\PLAIN.TXT", "mpp\\.MPP", "mpp\\a/b.MPP", "mpp\\a:b.MPP");
    CAPTURE(name);
    const auto loaded = loadEdited(
        [name](auto & saved)
        {
            saved.progress.map.fill(0);
            std::ranges::copy(name, saved.progress.map.begin());
        });
    checkFailure(loaded, name);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectHumanRosterWithoutABattleArmy", "[io][save][session]")
{
    const auto loaded = loadEdited([](auto & saved) { saved.players.back() = saved.players.front(); });
    checkFailure(loaded, "more players");
}

TEST_CASE_METHOD(PresetSave, "SaveSlot_Should_PlaceTutorialDifficultyBeforeRegionVersion", "[io][save][session]")
{
    CHECK(saved().substr(2331, 8) == "\x32\0\0\0\x10\x04\0\0"sv);
}

TEST_CASE_METHOD(PresetSave, "SaveSlot_Should_StartQuickBattleWithRosterPresenceInsteadOfDifficulty", "[io][save][session]")
{
    session.flags = session_flag::quickBattle;
    CHECK(saved().substr(2331, 4) == "\x01\0\0\0"sv);
}

TEST_CASE_METHOD(PresetSave, "LoadSlot_Should_DrawTutorialEnemyAtNormalDifficulty", "[io][save][session]")
{
    CHECK(reachesEnemyDraw(saved()));
}

TEST_CASE_METHOD(PresetSave, "LoadSlot_Should_RejectTutorialBeforeEnemyDraw_If_DifficultyIsWrong", "[io][save][session]")
{
    session.difficulty = 75;
    CHECK_FALSE(reachesEnemyDraw(saved()));
}

TEST_CASE_METHOD(PresetSave, "LoadSlot_Should_DrawOpeningEnemyAtCampaignDifficulty", "[io][save][session]")
{
    session.flags = session_flag::opening;
    session.difficulty = 75;
    CHECK(reachesEnemyDraw(saved()));
}

TEST_CASE_METHOD(PresetSave, "LoadSlot_Should_RejectOpeningBeforeEnemyDraw_If_ResourcePointsAreNonzero", "[io][save][session]")
{
    session.flags = session_flag::opening;
    session.difficulty = 75;
    session.resourcePoints = 1;
    CHECK_FALSE(reachesEnemyDraw(saved()));
}

TEST_CASE_METHOD(PresetSave, "LoadSlot_Should_RejectOrkTutorialBeforeEnemyDraw", "[io][save][session]")
{
    session.armyType = army_type::ork;
    CHECK_FALSE(reachesEnemyDraw(saved()));
}
