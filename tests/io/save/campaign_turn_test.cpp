#include "fl/battle/army.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "support/campaign_battle.hpp"
#include "support/sprite_files.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <string>

namespace
{

using test_support::littleDword;
using test_support::littleWord;

struct StrategicSave : test_support::CampaignBattle
{
    StrategicSave()
    {
        session.battle.reset();
        session.strategicMap = std::make_unique<StrategicMap>();
        session.turn = 0;
    }

    static std::string messages(std::initializer_list<int> ids)
    {
        auto table = littleWord(ids.size());
        for (const auto id : ids)
        {
            table += littleWord(id) + littleWord(1) + "?";
        }
        return table;
    }

    void writeStrategicMap() const
    {
        // One plane of uncompressed, unclaimed pixels in a 128-byte PCX header.
        constexpr int width = 1226;
        constexpr int height = 714;
        auto mask = littleDword(0x0801050a) + littleDword(0) + littleWord(width - 1) + littleWord(height - 1);
        mask.resize(65);
        mask += '\x01' + littleWord(width);
        mask.resize(128 + width * height);
        REQUIRE(std::filesystem::create_directory(root / "pcx"));
        write("pcx/newmap3.pcx", mask);
        write("bin/stratmap.img", image(width, height, 1));
        write("tga/mapscrn.tga", read("tga/setup.tga"));
        auto dialog = std::string(10, 0) + littleWord(15);
        for (int i = 0; i < 15; i++)
        {
            dialog += control();
        }
        write("spmarine.res", resources({{"MapScrn", dialog}, {"StratMapStr", messages({126, 127, 128})}}));
        write("globstr.res", resources({{"Strings", messages({10007, 1013})}}));
    }
};

} // namespace

TEST_CASE_METHOD(StrategicSave, "SaveSlot_Should_RefuseStrategicAutosave", "[io][save][campaign]")
{
    write("0.dat", "Previous battle");
    const auto saved = saveSlot(game.get(), 0, "Map");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Unsupported);
    CHECK(read("0.dat") == "Previous battle");
}

TEST_CASE_METHOD(StrategicSave, "SaveSlot_Should_RequireRegimentOnStrategicMap", "[io][save][campaign]")
{
    session.campaignRegimentCount = 0;
    const auto saved = saveSlot(game.get(), 1, "Map");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Unsupported);
}

TEST_CASE_METHOD(StrategicSave, "SaveSlot_Should_RejectUnfinishedTransitionToBattle", "[io][save][campaign]")
{
    session.battle = std::make_unique<Battle>();
    const auto saved = saveSlot(game.get(), 1, "Map");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::Unsupported);
}

TEST_CASE_METHOD(StrategicSave, "SaveSlot_Should_PreservePreviousMap_If_MapResourcesAreMissing", "[io][save][campaign]")
{
    write("2.dat", "Previous campaign");
    const auto saved = saveSlot(game.get(), 2, "Map");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
    CHECK(read("2.dat") == "Previous campaign");
}

TEST_CASE_METHOD(StrategicSave, "LoadSlot_Should_ReopenStrategicMapWithEditorResourcePoints", "[io][save][campaign]")
{
    writeStrategicMap();
    game->editorResourcePoints = 1234;
    reload();
    CHECK(game->screen == Screen::StrategicMap);
    CHECK(session.armies.front().roster.resourcePoints == 1234);
}

TEST_CASE_METHOD(StrategicSave, "LoadSlot_Should_LeaveBattleForSavedStrategicMap", "[io][save][campaign]")
{
    writeStrategicMap();
    REQUIRE(saveSlot(game.get(), 2, "Campaign"));
    session.strategicMap.reset();
    session.battle = std::make_unique<Battle>();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(game->screen == Screen::StrategicMap);
    CHECK_FALSE(session.battle);
}

TEST_CASE_METHOD(StrategicSave, "LoadSlot_Should_KeepResourcePoints_If_OnlySaveSlotHeaderRemains", "[io][save][campaign]")
{
    const auto saved = captureSave(*game, 2, "Map");
    REQUIRE(saved);
    const auto bytes = save_io::encode(saved->saveSlotRecord);
    write("2.dat", std::string{bytes.begin(), bytes.end()});
    session.resourcePoints = 1500;
    REQUIRE_FALSE(loadSlot(game.get(), 2));
    CHECK(session.resourcePoints == 1500);
}

TEST_CASE_METHOD(StrategicSave, "LoadSlot_Should_PreferFirstOccupiedFriendlyRegionForSharedMap", "[io][save][campaign]")
{
    writeStrategicMap();
    reload();
    CHECK(session.enemyRegion == 2);
}

TEST_CASE_METHOD(StrategicSave, "LoadSlot_Should_RestoreOrkArmyOnStrategicMap", "[io][save][campaign]")
{
    writeStrategicMap();
    session.armyType = army_type::ork;
    reload();
    CHECK(session.armyType == army_type::ork);
}

TEST_CASE_METHOD(StrategicSave, "LoadSlot_Should_FallBackToSelectedRegiment_If_NoBattlefieldMatches", "[io][save][campaign]")
{
    writeStrategicMap();
    REQUIRE(loadEdited([](auto & saved) { saved.progress.map = {'m', 'p', 'p', '\\', 'O', 'L', 'D', '.', 'M', 'P', 'P'}; }));
    CHECK(session.enemyRegion == 4);
}

TEST_CASE_METHOD(StrategicSave, "LoadSlot_Should_SkipSharedMapWithDifferentScenario", "[io][save][campaign]")
{
    writeStrategicMap();
    session.regions.at(2).scenario = 801;
    reload();
    CHECK(session.enemyRegion == 4);
}

TEST_CASE_METHOD(StrategicSave, "CaptureSave_Should_UseCurrentBattlefieldOverPreviousCampaignPath", "[io][save][campaign]")
{
    session.campaign_path = {'m', 'p', 'p', '\\', 'O', 'L', 'D', '.', 'M', 'P', 'P'};
    const auto saved = captureSave(*game, 2, "Map");
    REQUIRE(saved);
    CHECK(std::string{saved->progress.map.data()} == "mpp\\PLAIN.MPP");
}
