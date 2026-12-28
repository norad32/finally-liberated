#include "fl/battle/event.hpp"
#include "fl/battle_view/announcements.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/battle_feedback.hpp"
#include "support/typeface.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>
#include <vector>

namespace
{

struct Announcement : test_support::BattleFeedback
{
    Announcement()
    {
        game->screen = Screen::HumanPhase;
        game->session.battle->awaitingStart = true;
        game->session.units.front().target = -1;
        game->session.units.front().movementPoints = 1;
    }
};

} // namespace

TEST_CASE_METHOD(Announcement, "AnnouncementInput_Should_PlayConfirmationBeforeSelectedVoice", "[battle][feedback]")
{
    announcementInput(game.get(), {.type = EventType::Key, .key = key_code::enter});
    const std::vector<test_support::Sample> expected{
        {.site = "progress_sound:1", .key = 1, .volume = 57, .pan = 64},
        {.site = "progress_sound:1", .key = 2, .volume = 57, .pan = 64},
        {.site = "selection_voice:1", .key = 4020, .volume = 39, .pan = 64},
    };
    CHECK(samples == expected);
}

TEST_CASE_METHOD(Announcement, "AnnouncementInput_Should_KeepVoiceAudible_If_EffectsAreMuted", "[battle][feedback]")
{
    game->options.effects = 0;
    announcementInput(game.get(), {.type = EventType::Down, .x = 300, .y = 240});
    announcementInput(game.get(), {.type = EventType::Up, .x = 300, .y = 240});
    const std::vector<test_support::Sample> expected{
        {.site = "selection_voice:1", .key = 4020, .volume = 39, .pan = 64},
    };
    CHECK(samples == expected);
}

TEST_CASE_METHOD(Announcement, "AnnouncementInput_Should_StaySilent_If_ReleasedOutsideButton", "[battle][feedback]")
{
    announcementInput(game.get(), {.type = EventType::Down, .x = 300, .y = 240});
    announcementInput(game.get(), {.type = EventType::Up, .x = 340, .y = 240});
    CHECK(samples.empty());
}

namespace
{

struct FailedAutosave : Announcement
{
    test_support::Typeface typeface;

    FailedAutosave()
    {
        battle_announcements::listen(*game);
        game->font = Asset::borrow(typeface.file());
        game->options.autosave = 1;
        game->saves = "/missing";
        game->session.turn = 1;
        type.flags = unit_type_flag::vehicle;
    }

    void startPhase()
    {
        game->events(battle_event::AutosaveDue{});
        game->screen = Screen::HumanPhase;
        announcementInput(game.get(), {.type = EventType::Key, .key = key_code::enter});
    }
};

} // namespace

TEST_CASE_METHOD(FailedAutosave, "AnnouncementInput_Should_ReportFailedAutosave", "[battle][autosave]")
{
    startPhase();
    CHECK(game->screen == Screen::Disabled);
    CHECK(std::string_view{game->session.battleView->order_error.data()}.contains("autosave"));
}

TEST_CASE_METHOD(FailedAutosave, "AnnouncementInput_Should_ReportFailedAutosaveOnlyOnce", "[battle][autosave]")
{
    startPhase();
    startPhase();
    CHECK(game->screen != Screen::Disabled);
}
