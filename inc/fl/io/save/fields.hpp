#pragma once

#include "fl/battle/phase.hpp"
#include "fl/io/save/save_game.hpp"
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

struct Battle;
struct Game;
struct Reader;

namespace save_io
{

// Whether a field still spreads. It has no place in a save until it has settled.
[[nodiscard]] bool isFieldSpreading(const Battle & battle);
// Empty if a field is still spreading.
[[nodiscard]] std::optional<std::vector<SavedPulse>> capturePulses(const Battle & battle);
[[nodiscard]] bool restorePulses(Game & game, std::span<const SavedPulse> saved, Phase phase);
[[nodiscard]] std::vector<uint8_t> savePulses(const Battle & battle);
[[nodiscard]] bool loadPulses(Game * game, Reader * reader, Phase phase);

} // namespace save_io
