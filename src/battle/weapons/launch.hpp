#pragma once

struct BattleGame;
struct Position;
struct Unit;

namespace combat_effects
{

void launch(BattleGame * game, Unit * left, Unit * target, int slot, int previous, Position * cell);

} // namespace combat_effects
