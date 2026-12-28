#pragma once

#include "fl/battle/grid.hpp"
#include <optional>

struct BattleGame;
struct Unit;

void pauseSearch(BattleGame & game);

[[nodiscard]] std::optional<Position> chooseTile(BattleGame & game, Unit & unit);
