#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/state.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/game.hpp"
#include "fl/session.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/briefing.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <new>
#include <string_view>

namespace
{

struct Briefing : test_support::Briefing
{
    std::unique_ptr<Game> game = std::make_unique<Game>();

    Briefing() { game->root = root.c_str(); }
};

struct Leaving
{
    std::unique_ptr<Game> game = std::make_unique<Game>();

    Leaving()
    {
        game->screen = Screen::Leave;
        game->session.viewer = 1;
        game->session.currentPlayer = 1;
        game->session.flags = session_flag::quickBattle;
        game->session.battle = std::make_unique<Battle>();
        game->buttons.at(6).rect = {.x = 10, .y = 20, .w = 4, .h = 3};
    }
};

} // namespace

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_RequireTheDeploymentDialog", "[battle][session]")
{
    write("spmarine.res", resources({}));
    CHECK_FALSE(loadSessionResources(game.get()));
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_FailWithoutTheResourceFile", "[battle][session]")
{
    REQUIRE(std::filesystem::remove(root / "spmarine.res"));
    CHECK_FALSE(loadSessionResources(game.get()));
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_UseThePresetRegimentAndCommander", "[battle][session]")
{
    const bool opening = GENERATE(false, true);
    CAPTURE(opening);
    auto & session = game->session;
    session.flags = opening ? session_flag::opening : session_flag::tutorial;
    writeBriefing();
    REQUIRE(loadSessionResources(game.get()));
    CHECK(std::string_view{session.regiment.data()} == (opening ? "First" : "Cadets"));
    CHECK(std::string_view{session.company.at(1).data()} == (opening ? "Lane" : "Chen"));
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_KeepTheCampaignRegiment", "[battle][session]")
{
    game->session.campaignRegimentCount = 1;
    game->session.regiment = {'F', 'o', 'x'};
    writeBriefing();
    REQUIRE(loadSessionResources(game.get()));
    CHECK(std::string_view{game->session.regiment.data()} == "Fox");
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_AddressTheDefenderDuringACounterattack", "[battle][session]")
{
    auto & session = game->session;
    session.flags = session_flag::defence;
    session.viewer = 1;
    setOnlyHuman(session, 1);
    writeBriefing();
    REQUIRE(loadSessionResources(game.get()));
    CHECK(std::string_view{session.armies.front().armyLeader.data()} == "Rok");
    CHECK(std::string_view{session.armies.at(1).armyLeader.data()} == "Vale");
    CHECK(std::string_view{session.view.caption.data()} == "Vale reports");
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_RejectAMissingName", "[battle][session]")
{
    const auto missing = GENERATE(as<size_t>{}, 2, 3, 4, 5);
    CAPTURE(missing);
    names.at(missing).first = 0;
    writeBriefing();
    CHECK_FALSE(loadSessionResources(game.get()));
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_RequireTheArmyLeaderAtTheStartOfTheCaption", "[battle][session]")
{
    writeBriefing("Report from %s");
    CHECK_FALSE(loadSessionResources(game.get()));
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_RequireTheBriefingAnnouncement", "[battle][session]")
{
    writeBriefing("");
    CHECK_FALSE(loadSessionResources(game.get()));
}

TEST_CASE_METHOD(Briefing, "LoadSessionResources_Should_KeepTheRestoredCaptionWithoutPresetNames", "[battle][session]")
{
    game->session.restored = true;
    game->session.view.caption = {'O', 'l', 'd'};
    REQUIRE(loadSessionResources(game.get()));
    CHECK(std::string_view{game->session.view.caption.data()} == "Old");
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_ReturnToTheMenuFromDeployment", "[battle][session]")
{
    game->session.flags |= session_flag::deployment;
    endSession(game.get());
    CHECK(game->screen == Screen::Menu);
    CHECK(game->session.flags == session_flag::quickBattle);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_RememberThePlayerLeavingAQuickBattleOrCounterattack", "[battle][session]")
{
    game->session.flags = GENERATE(session_flag::quickBattle, session_flag::defence);
    CAPTURE(game->session.flags);
    endSession(game.get());
    CHECK(game->session.viewer == 1);
    CHECK(game->session.currentPlayer == 1);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_ResetThePlayerAfterATutorial", "[battle][session]")
{
    game->session.flags = session_flag::tutorial;
    endSession(game.get());
    CHECK(game->session.viewer == 0);
    CHECK(game->session.currentPlayer == 0);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_RememberTheViewerLeavingTheStrategicMap", "[battle][session]")
{
    game->session.flags = 0;
    game->session.strategicMap.reset(new (std::nothrow) StrategicMap{});
    REQUIRE(game->session.strategicMap);
    endSession(game.get());
    CHECK(game->session.viewer == 1);
    CHECK(game->session.currentPlayer == 0);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_RetainTheRegionsOnlyForANewQuickBattle", "[battle][session]")
{
    const bool restored = GENERATE(false, true);
    CAPTURE(restored);
    game->session.restored = restored;
    game->session.regionCount = 2;
    endSession(game.get());
    CHECK(game->session.regionCount == (restored ? 0 : 2));
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_KeepTheMapDimensionsAfterReleasingTheTiles", "[battle][session]")
{
    auto & map = game->session.map;
    map.width = 9;
    map.height = 12;
    map.tiles.allocate(108);
    REQUIRE(map.tiles);
    endSession(game.get());
    CHECK_FALSE(map.tiles);
    CHECK(map.width == 9);
    CHECK(map.height == 12);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_OnlyFocusMenuButtonsInsideTheirBounds", "[battle][session]")
{
    const int x = GENERATE(9, 10, 13, 14);
    const int y = GENERATE(19, 20, 22, 23);
    CAPTURE(x, y);
    game->x = x;
    game->y = y;
    game->focus = 1;
    endSession(game.get());
    const bool inside = ((x == 10) || (x == 13)) && ((y == 20) || (y == 22));
    CHECK(game->focus == (inside ? 6 : 1));
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_HighlightTheButtonUnderThePointerAfterResuming", "[battle][session]")
{
    game->x = 10;
    game->y = 20;
    game->session.resumed_loop = true;
    endSession(game.get());
    CHECK(game->hover == 6);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_RefreshTheMenuAfterAPendingHint", "[battle][session]")
{
    const bool refresh = GENERATE(false, true);
    CAPTURE(refresh);
    game->session.battleView->refresh_hint = refresh;
    game->session.battleView->await_hover = !refresh;
    endSession(game.get());
    CHECK(game->hover == -1);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_RefreshTheMenuAfterLeavingOpeningDeployment", "[battle][session]")
{
    game->session.battle.reset();
    game->session.flags = session_flag::opening | session_flag::deployment;
    endSession(game.get());
    CHECK(game->hover == -1);
}

TEST_CASE_METHOD(Leaving, "EndSession_Should_RefreshTheMenuAfterLossesInARestoredCampaign", "[battle][session]")
{
    game->session.restored = true;
    game->session.flags = session_flag::tacticalSave;
    const int losses = GENERATE(0, 1);
    CAPTURE(losses);
    game->session.battle->lossCount = losses;
    endSession(game.get());
    CHECK(game->hover == (losses == 1 ? -1 : -2));
}
