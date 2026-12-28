#pragma once

struct BattleGame;
struct Map;
struct Position;

void markMovingBarrageNeighbours(Map & map, Position centre);
void advanceMovingBarrages(BattleGame & game, int elapsed);

namespace weapon
{

void markVortex(Map & map, Position centre);

} // namespace weapon
