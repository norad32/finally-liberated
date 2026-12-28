#pragma once

struct BattleGame;
struct Projectile;
struct MovingBarrage;

namespace weapon
{

void scatterVortex(BattleGame & game, Projectile & shot);
void vortexDamage(BattleGame & game, const MovingBarrage & vortex);

void resolveVortex(BattleGame & game, MovingBarrage & vortex);
void tickVortexDrift(BattleGame & game, MovingBarrage & vortex, int elapsed);

} // namespace weapon
