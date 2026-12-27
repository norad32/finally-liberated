#pragma once

#include "fl/battle/grid.hpp"
#include <optional>

struct BattleGame;
struct Unit;

// Calls the hook of a computer turn that takes long.
void pauseSearch(BattleGame & game);

// The best tile within reach. Empty if no tile is worth more than none.
[[nodiscard]] std::optional<Position> chooseTile(BattleGame & game, Unit & unit);
