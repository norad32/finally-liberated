#pragma once

struct BattleGame;
struct Projectile;
struct Pulse;

namespace weapon
{

void scatterVortex(BattleGame & game, Projectile & shot);
void startVortex(BattleGame & game, const Projectile & shot);
void vortexDamage(BattleGame & game, const Pulse & field);

void resolveVortex(BattleGame & game, Pulse & field);
void tickVortexDrift(BattleGame & game, Pulse & field, int elapsed);

} // namespace weapon
