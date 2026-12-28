#pragma once

#include "fl/io/save.hpp"
#include <cstdint>
#include <expected>
#include <span>

struct Game;

namespace save_io
{

struct SaveGame;

// Builds a second game from the save and drops it again.
[[nodiscard]] std::expected<void, LoadError> canLoad(const Game & game, const SaveGame & saved);
[[nodiscard]] std::expected<Repairs, LoadError> restoreSlot(Game & game, std::span<const uint8_t> bytes);

} // namespace save_io
