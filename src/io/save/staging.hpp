#pragma once

#include "fl/io/save.hpp"
#include <expected>

class Asset;
struct File;
struct Game;

namespace save_io
{

// Loads the save into a second game and drops it again.
[[nodiscard]] std::expected<void, LoadError> canLoad(Game & game, File contents);
// The restored session's regional and roster slices keep the file alive.
[[nodiscard]] std::expected<void, LoadError> restoreSlot(Game & game, Asset file);

} // namespace save_io
