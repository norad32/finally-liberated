#pragma once
#include <cstdint>
#include <span>

struct Game;

namespace audio
{

inline constexpr unsigned fadeDuration_ms = 2'000;

struct Transition
{
    unsigned interval_ms{};
    int track{}; // Zero fades out the active stream.
};

struct Fades
{
    Transition current;
    Transition queued;
    uint64_t due_ms{};
    int savedLevel{};
    int step{};
    int resumeTheme{};
};

void fadeMusic(Game & game);
void setMusicLevel(Game & game, int volume);
void serviceMusic(Game & game, uint64_t now_ms);
void mixMusicBlock(Game & game, std::span<float> stereo);

} // namespace audio
