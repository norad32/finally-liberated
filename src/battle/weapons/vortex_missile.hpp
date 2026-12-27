#pragma once

struct BattleGame;
struct Projectile;
struct Pulse;

namespace combat_effects
{

void scatterVortex(BattleGame & game, Projectile & shot);
void startVortex(BattleGame & game, const Projectile & shot);
void vortexDamage(BattleGame & game, const Pulse & field);

} // namespace combat_effects
