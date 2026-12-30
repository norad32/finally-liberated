#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/battle_feedback.hpp"
#include "support/private_directory.hpp"
#include "support/typeface.hpp"
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string_view>

namespace
{

struct BattleOptions : test_support::BattleFeedback
{
    test_support::Typeface typeface;
    test_support::PrivateDirectory directory;
    const std::filesystem::path profile = directory.root / "epic.ini";

    BattleOptions()
    {
        game->ini = profile.c_str();
        game->font = Asset::borrow(typeface.file());
        game->session.view.leave = {'L', 'e', 'a', 'v', 'e', '?'};
        game->screen = Screen::Options;
        handleInput(game.get(), {.type = EventType::KeyboardFocus, .key = 1});
        auto & controls = game->session.battleView->optionsScreen.controls;
        controls.front().id = 102;
        controls.front().rect = {.w = 20, .h = 20};
        controls.back().id = 2102;
        controls.back().rect = {.x = 20, .w = 20, .h = 20};
    }

    void click(int x) const
    {
        handleInput(game.get(), {.type = EventType::Down, .x = x, .y = 10});
        handleInput(game.get(), {.type = EventType::Up, .x = x, .y = 10});
    }

    void acknowledgeFailure() const
    {
        REQUIRE(game->screen == Screen::Disabled);
        REQUIRE(std::string_view{game->session.battleView->order_error.data()}.contains("save the options"));
        handleInput(game.get(), {.type = EventType::Key, .key = key_code::enter});
    }
};

} // namespace

TEST_CASE_METHOD(BattleOptions, "OptionsInput_Should_ReturnToBattleAfterWarning_If_BackCannotSave", "[ui][options]")
{
    click(10);
    acknowledgeFailure();
    CHECK(game->screen == Screen::Battle);
}

TEST_CASE_METHOD(BattleOptions, "OptionsInput_Should_ReturnToBattleAfterWarning_If_EscapeCannotSave", "[ui][options]")
{
    handleInput(game.get(), {.type = EventType::Key, .key = key_code::escape});
    acknowledgeFailure();
    CHECK(game->screen == Screen::Battle);
}

TEST_CASE_METHOD(BattleOptions, "OptionsInput_Should_AskToLeaveAfterWarning_If_ExitCannotSave", "[ui][options]")
{
    click(30);
    acknowledgeFailure();
    CHECK(game->screen == Screen::Leave);
}

TEST_CASE_METHOD(BattleOptions, "OptionsInput_Should_AskToLeaveImmediately_If_ExitSavesOptions", "[ui][options]")
{
    directory.write("epic.ini", "[Options]\n");
    click(30);
    CHECK(game->screen == Screen::Leave);
}
