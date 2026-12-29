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

[[nodiscard]] bool isMovingBarrageSpreading(const Battle & battle);
[[nodiscard]] std::optional<std::vector<SavedMovingBarrage>> captureMovingBarrages(const Battle & battle);
[[nodiscard]] bool restoreMovingBarrages(Game & game, std::span<const SavedMovingBarrage> saved, BattleActivity activity);
[[nodiscard]] std::vector<uint8_t> saveMovingBarrages(const Battle & battle);
[[nodiscard]] bool loadMovingBarrages(Game * game, Reader * reader, BattleActivity activity);

} // namespace save_io
