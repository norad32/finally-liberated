#include "fl/game.hpp"
#include "fl/music.hpp"
#include "support/private_directory.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>
#include <new>
#include <ranges>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct Playback : test_support::PrivateDirectory
{
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    Playback()
    {
        REQUIRE(game);
        game->root = root.c_str();
        game->screen = Screen::Battle;
        game->session.battle = std::make_unique<Battle>();
        game->playlist = {1, 2};
        audio::setMusicLevel(*game, 100);
        std::filesystem::create_directory(root / "music");

        // Constant stereo PCM, one active channel per track. No audio device is involved.
        std::string left;
        std::string right;

        for (int i = 0; i < 1024; i++)
        {
            left += "\0\x40\0\0"sv;
            right += "\0\0\0\x40"sv;
        }

        write("music/1.mus", left);
        write("music/2.mus", right);
    }

    using Output = std::array<float, 1024>;

    [[nodiscard]] Output render() const
    {
        Output stereo{};
        audio::mixMusicBlock(*game, stereo);
        return stereo;
    }

    void playLeft() const
    {
        startTrack(game.get(), 1);
        REQUIRE(std::ranges::max(render()) > 0.0F);
    }

    void finishTrack() const
    {
        playLeft();
        std::array<float, 8192> tail{};
        audio::mixMusicBlock(*game, tail);
        REQUIRE(render() == Output{});
        pollPlaylist(game.get(), 0);
    }
};

} // namespace

TEST_CASE_METHOD(Playback, "MixSamples_Should_KeepRightChannelSilent_If_TrackIsLeftOnly", "[audio][music]")
{
    startTrack(game.get(), 1);
    Output stereo{};
    mixSamples(game.get(), stereo.data(), stereo.size() / 2);
    REQUIRE(std::ranges::max(stereo) > 0.0F);

    const auto right = stereo | std::views::drop(1) | std::views::stride(2);
    CHECK(std::ranges::all_of(right, [](float value) { return value == 0.0F; }));
}

TEST_CASE_METHOD(Playback, "SetMusicLevel_Should_SilencePlayingTrackAtZero", "[audio][music]")
{
    playLeft();
    audio::setMusicLevel(*game, 0);
    CHECK(render() == Output{});
}

TEST_CASE_METHOD(Playback, "SetMusicLevel_Should_RestorePlaybackWithoutRestart_If_Unmuted", "[audio][music]")
{
    playLeft();
    audio::setMusicLevel(*game, 0);
    REQUIRE(render() == Output{});
    audio::setMusicLevel(*game, 50);
    CHECK(std::ranges::max(render()) > 0.0F);
}

TEST_CASE_METHOD(Playback, "SetMusicLevel_Should_AttenuateRunningTrack_If_LevelDrops", "[audio][music]")
{
    playLeft();
    const float loud = std::ranges::max(render());
    audio::setMusicLevel(*game, 25);
    const float quiet = std::ranges::max(render());
    REQUIRE(quiet > 0.0F);
    CHECK(quiet < loud);
}

TEST_CASE_METHOD(Playback, "StartTrack_Should_LeaveOutputSilent_If_AudioIsUnavailable", "[audio][music]")
{
    game->audio_unavailable = true;
    startTrack(game.get(), 1);
    CHECK(render() == Output{});
}

TEST_CASE_METHOD(Playback, "StopTrack_Should_CancelQueuedTrackChange", "[audio][music]")
{
    audio::setMusicLevel(*game, 1);
    playLeft();
    startTrack(game.get(), 2);
    stopTrack(game.get());
    audio::serviceMusic(*game, 0);
    audio::serviceMusic(*game, 100);
    CHECK(render() == Output{});
}

TEST_CASE_METHOD(Playback, "ServiceMusic_Should_StartQueuedTrackAfterFadeOut", "[audio][music]")
{
    audio::setMusicLevel(*game, 1);
    playLeft();
    startTrack(game.get(), 2);
    audio::serviceMusic(*game, 0);
    audio::serviceMusic(*game, 100);
    CHECK(render().back() > 0.0F);
}

TEST_CASE_METHOD(Playback, "ServiceMusic_Should_WaitUntilNextFadeStep_If_PolledEarly", "[audio][music]")
{
    audio::setMusicLevel(*game, 2);
    playLeft();
    audio::fadeMusic(*game);
    audio::serviceMusic(*game, 100);
    audio::serviceMusic(*game, 114);
    CHECK(std::ranges::max(render()) > 0.0F);
}

TEST_CASE_METHOD(Playback, "ServiceMusic_Should_StopPlaybackAtLastFadeStep", "[audio][music]")
{
    audio::setMusicLevel(*game, 2);
    playLeft();
    audio::fadeMusic(*game);
    audio::serviceMusic(*game, 100);
    audio::serviceMusic(*game, 115);
    CHECK(render() == Output{});
}

TEST_CASE_METHOD(Playback, "PollPlaylist_Should_WaitTwoTicksAfterTrackEnds", "[audio][music]")
{
    finishTrack();
    pollPlaylist(game.get(), 1);
    CHECK(render() == Output{});
}

TEST_CASE_METHOD(Playback, "PollPlaylist_Should_PlayNextTrackAfterCountdown", "[audio][music]")
{
    finishTrack();
    pollPlaylist(game.get(), 2);
    CHECK(render().back() > 0.0F);
}
