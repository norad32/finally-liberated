#include "fl/music.hpp"
#include "audio/resampler.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/music_filter.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <span>
#include <utility>

namespace
{

constexpr int inputRate_Hz = 22'050;
using audio::maximumLevel;
using audio::outputRate_Hz;
constexpr unsigned changeDuration_ms = 5'000;
constexpr int fullVolume = 100;
constexpr size_t channels = 2;
constexpr size_t refillFrames = 4'096;

using StereoOutput = std::span<float, channels>;
using audio::PcmFrame;
using audio::filter::taps;

} // namespace

struct Music
{
    Music(const char * root, int track, int volume) : descriptor_(openMusic(root, track)) { setLevel(volume); }

    Music(const Music &) = delete;
    Music & operator=(const Music &) = delete;
    Music(Music &&) = delete;
    Music & operator=(Music &&) = delete;

    ~Music()
    {
        if (isOpen())
        {
            closeMusic(descriptor_);
        }
    }

    [[nodiscard]] bool isOpen() const { return descriptor_ >= 0; }
    void setLevel(int level);
    void beginBlock(unsigned frames) { clock_.beginBlock(frames); }
    [[nodiscard]] bool render(StereoOutput output);

private:
    void refill();

    const int descriptor_;
    float gain_{};

    audio::filter::Clock clock_{inputRate_Hz};
    int64_t start_{};
    int64_t end_{};
    bool exhausted_{};
    std::array<PcmFrame, refillFrames + taps> pcm_{};
};

void Music::setLevel(int level)
{
    gain_ = audio::gainForLevel(std::min(level, fullVolume));
}

void Music::refill()
{
    const std::span buffer{pcm_};
    const auto history = buffer.last<taps>();
    memcpy(buffer.data(), history.data(), history.size_bytes());
    start_ = end_;
    const auto input = buffer.subspan<taps>();
    const size_t count = readMusic(descriptor_, input);
    end_ += static_cast<int64_t>(count);
    exhausted_ = count < input.size();

    if (exhausted_)
    {
        const auto silence = input.subspan(count);
        memset(silence.data(), 0, silence.size_bytes());
    }
}

bool Music::render(StereoOutput output)
{
    const auto [first, fraction] = clock_.advance();

    if ((first + taps) <= 0)
    {
        return true;
    }

    if (((first + taps) > end_) && !exhausted_)
    {
        refill();
    }

    if (first >= end_)
    {
        return false;
    }

    // The history covers negative offsets down to -taps. At EOF the last
    // window can run off the buffer, with the missing taps contributing zero.
    const auto offset = static_cast<size_t>(first - start_ + taps);
    const size_t count = std::min<size_t>(taps, pcm_.size() - offset);
    const auto frame =
        audio::filter::resample<channels>(fraction, count, [this, offset](size_t i) { return pcm_.at(offset + i); });
    output.front() = std::fma(frame.front(), gain_, output.front());
    output.back() = std::fma(frame.back(), gain_, output.back());

    return true;
}

void ReleaseAudio::operator()(Music * stream) const noexcept
{
    delete stream;
}

void stopTrack(Game * game)
{
    game->music.reset();
    game->fades = {};
}

namespace
{

void beginTrack(Game & game, int track, int volume)
{
    game.music.reset(new (std::nothrow) Music{game.root, track, volume});

    if (game.music && !game.music->isOpen())
    {
        game.music.reset();
    }
}

void enqueue(audio::Fades & fades, unsigned duration_ms, int track)
{
    // Win32 arms each request separately. A third request is discarded,
    // even if it is the second half of a change of track.
    const audio::Transition request{.interval_ms = duration_ms / maximumLevel, .track = track};

    if (fades.current.interval_ms == 0)
    {
        fades.current = request;
    }
    else if (fades.queued.interval_ms == 0)
    {
        fades.queued = request;
    }
}

void updateTheme(Game & game)
{
    // Staging a save or neighboring battle can cross the menu internally.
    // Only dispatch the theme when that screen reaches the host.
    if ((game.screen != Screen::Menu) && (game.screen != Screen::StrategicMap))
    {
        game.theme = 0;
        game.fades.resumeTheme = 0;
        return;
    }

    const int theme = (game.screen == Screen::Menu) ? 1 : 2;

    if (game.theme == theme)
    {
        return;
    }

    game.theme = theme;

    if (!game.music)
    {
        startTrack(&game, theme);
    }
    else if ((game.fades.current.interval_ms != 0) && (game.fades.current.track == 0))
    {
        // The menu and Strategic Map poll through a running fade before
        // checking for silence. Let the device finish it asynchronously.
        game.fades.resumeTheme = theme;
    }
}

} // namespace

void audio::fadeMusic(Game & game)
{
    if (game.music)
    {
        enqueue(game.fades, fadeDuration_ms, 0);
    }
}

void audio::setMusicLevel(Game & game, int volume)
{
    game.requested_volume = volume;

    if (game.music)
    {
        game.music->setLevel(volume);
    }
}

void audio::serviceMusic(Game & game, uint64_t now_ms)
{
    auto & fades = game.fades;
    const auto current = fades.current;

    if ((current.interval_ms == 0) || (now_ms < fades.due_ms))
    {
        return;
    }

    const bool rising = current.track != 0;

    if (fades.step == 0)
    {
        fades.savedLevel = game.requested_volume;
        fades.due_ms = now_ms;

        if (rising)
        {
            beginTrack(game, current.track, 0);
        }
    }

    // The first step is immediate. A late service poll takes just one
    // step, retaining the original schedule and the volume at arming.
    fades.step++;
    fades.due_ms += current.interval_ms;
    const int step = std::min(fades.step, fades.savedLevel);

    if (game.music)
    {
        game.music->setLevel(rising ? step : fades.savedLevel - step);
    }

    if (step < fades.savedLevel)
    {
        return;
    }

    fades.current = std::exchange(fades.queued, {});
    fades.step = 0;
    fades.due_ms = 0;

    if (!rising)
    {
        game.music.reset();
        const int theme = std::exchange(fades.resumeTheme, 0);

        if ((theme != 0) && (fades.current.interval_ms == 0))
        {
            startTrack(&game, theme);
        }
    }
}

void startTrack(Game * game, int track)
{
    // Explicit restarts (including a return from the Codex) supersede
    // any countdown that was armed at the end of a battle track.
    if (game->session.battle)
    {
        constexpr int mutedTicks = 3;
        game->session.battle->music_delay = (game->requested_volume == 0) ? mutedTicks : 0;
    }

    if (game->audio_unavailable || (game->requested_volume == 0))
    {
        return;
    }

    if (game->music)
    {
        enqueue(game->fades, changeDuration_ms, 0);
        enqueue(game->fades, changeDuration_ms, track);
    }
    else
    {
        beginTrack(*game, track, game->requested_volume);
    }
}

void pollPlaylist(Game * game, int ticks)
{
    constexpr int afterTrackTicks = 2;
    int & delay = game->session.battle->music_delay;

    if (delay == 0)
    {
        if (!game->music)
        {
            delay = afterTrackTicks;
        }

        return;
    }

    if (ticks < delay)
    {
        delay -= ticks;
        return;
    }

    const std::span playlist{game->playlist};
    game->track_index = (game->track_index + 1) % static_cast<int>(playlist.size());
    startTrack(game, playlist.subspan(static_cast<size_t>(game->track_index)).front());
}

void audio::mixMusicBlock(Game & game, std::span<float> stereo)
{
    if (game.music)
    {
        game.music->beginBlock(static_cast<unsigned>(stereo.size() / channels));
    }

    while (game.music && (stereo.size() >= channels))
    {
        if (!game.music->render(stereo.first<channels>()))
        {
            game.music.reset();
        }

        stereo = stereo.subspan<channels>();
    }
}

void mixMusic(Game * game, float * stereo, size_t frames)
{
    updateTheme(*game);
    std::span output{stereo, frames * channels};

    while (!output.empty() && (game->music || (game->fades.current.interval_ms != 0)))
    {
        constexpr auto framesPerMs = outputRate_Hz / 1'000;
        audio::serviceMusic(*game, game->musicFrames / framesPerMs);
        game->musicFrames++;

        if (game->music && !game->music->render(output.first<channels>()))
        {
            game->music.reset();
        }

        output = output.subspan<channels>();
    }
}
