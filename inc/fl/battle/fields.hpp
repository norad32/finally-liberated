#pragma once

struct BattleGame;
struct Map;
struct Position;

void markPulseNeighbors(Map & map, Position center);
void advancePulses(BattleGame & game, int elapsed);

namespace weapon
{

void markVortex(Map & map, Position center);

} // namespace weapon
