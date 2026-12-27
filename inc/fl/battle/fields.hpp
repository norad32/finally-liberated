#pragma once

#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/unit.hpp"

struct BattleGame;
struct MatchState;

void launchPulsa(BattleGame * g, Unit * unit, Projectile * p);
void startPulse(BattleGame * g, const Projectile * shot);
void markPulseNeighbors(Map * map, Position center);
void advancePulses(BattleGame * g, int elapsed);
void pollPulses(BattleGame * g);
void pulseDamage(BattleGame * g, const Pulse * pulse);
void landPush(BattleGame * game, Unit * unit, const Push * push);
void rebuildFields(MatchState * s);

namespace combat_effects
{

void scatterVortex(BattleGame & game, Projectile & shot);
void startVortex(BattleGame & game, const Projectile & shot);
void vortexDamage(BattleGame & game, const Pulse & field);
void markVortex(Map & map, Position center);

} // namespace combat_effects
