#pragma once

#include "fl/battle/command.hpp"
#include <cstddef>
#include <optional>
#include <span>

struct Game;

// Repeats a battle from the state in which its log began. Returns the index of the first command
// that leads to a different state. The sound settings have to be the same, because sounds and the
// squad members share a random generator.
[[nodiscard]] std::optional<size_t> playBack(Game & game, std::span<const RecordedCommand> log);
