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

[[nodiscard]] bool isFieldSpreading(const Battle & battle);
[[nodiscard]] std::optional<std::vector<SavedPulse>> capturePulses(const Battle & battle);
[[nodiscard]] bool restorePulses(Game & game, std::span<const SavedPulse> saved, Phase phase);
[[nodiscard]] std::vector<uint8_t> savePulses(const Battle & battle);
[[nodiscard]] bool loadPulses(Game * game, Reader * reader, Phase phase);

} // namespace save_io
