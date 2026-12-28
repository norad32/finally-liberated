#pragma once

struct BattleGame;
struct Map;
struct Position;

void markPulseNeighbours(Map & map, Position centre);
void advancePulses(BattleGame & game, int elapsed);

namespace weapon
{

void markVortex(Map & map, Position centre);

} // namespace weapon
