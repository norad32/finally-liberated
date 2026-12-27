#pragma once

struct BattleGame;
struct Projectile;

void projectilePosition(const Projectile * projectile, int frame, int * x, int * y, int * z);
void advanceProjectiles(BattleGame * game, int elapsed);
