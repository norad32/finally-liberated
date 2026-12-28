#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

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
