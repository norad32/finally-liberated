#pragma once

#include "fl/battle/battle_activity.hpp"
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
[[nodiscard]] bool restorePulses(Game & game, std::span<const SavedPulse> saved, BattleActivity activity);
[[nodiscard]] std::vector<uint8_t> savePulses(const Battle & battle);
[[nodiscard]] bool loadPulses(Game * game, Reader * reader, BattleActivity activity);

} // namespace save_io
