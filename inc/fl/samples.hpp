#pragma once
#include <span>

struct Game;

namespace audio
{

unsigned playSample(Game & game, int key, int level);
[[nodiscard]] unsigned sampleBattleActivity(const Game & game, unsigned token);
void setSampleLevel(Game & game, unsigned token, int level);
void stopSample(Game & game, unsigned token);
[[nodiscard]] bool beginSampleBlock(Game & game, unsigned frames, std::span<const unsigned> order);
bool repeatSampleFrames(Game & game, unsigned token, unsigned first, unsigned end, unsigned distance);

} // namespace audio
