#pragma once

struct BattleGame;
struct Position;
struct Unit;

namespace weapon
{

void launch(BattleGame & game, Unit & attacker, Unit * target, int weaponSlotIndex, int previous, Position * tile);

} // namespace weapon
