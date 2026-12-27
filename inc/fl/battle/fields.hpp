#pragma once

struct BattleGame;
struct Map;
struct Battlefield;
struct Position;

void markPulseNeighbors(Map & map, Position center);
void advancePulses(BattleGame & game, int elapsed);
void rebuildForceFields(Battlefield & battlefield);

namespace weapon
{

void markVortex(Map & map, Position center);

} // namespace weapon
