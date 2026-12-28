#pragma once

#include "fl/io/save.hpp"
#include <expected>

class Asset;
struct File;
struct Game;

namespace save_io
{

// A preflight borrows the writer's bytes. A successful load must keep the
// backing asset alive for the restored session's regional and roster slices.
[[nodiscard]] std::expected<void, LoadError> validateSlot(Game & game, File contents, int slot);
[[nodiscard]] std::expected<void, LoadError> restoreSlot(Game & game, Asset file);

} // namespace save_io
