#pragma once

struct BattleGame;
struct Map;
struct MatchState;
struct Position;

void markPulseNeighbors(Map * map, Position center);
void advancePulses(BattleGame * g, int elapsed);
void rebuildFields(MatchState * s);

namespace combat_effects
{

void markVortex(Map & map, Position center);

} // namespace combat_effects
