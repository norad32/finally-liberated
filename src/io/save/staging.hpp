#pragma once

#include "fl/io/save.hpp"
#include <expected>

struct File;
struct Game;

namespace save_io
{

// Loads the save into a second game and drops it again.
[[nodiscard]] std::expected<void, LoadError> canLoad(Game & game, File contents);
[[nodiscard]] std::expected<void, LoadError> restoreSlot(Game & game, File file);

} // namespace save_io
