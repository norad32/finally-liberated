#pragma once

#include "fl/battle/effects.hpp"

struct BattleGame;

void projectilePosition(const Projectile * projectile, int frame, int * x, int * y, int * z);
bool advanceDrop(const Unit * unit, Projectile * projectile, int elapsed);
void advanceProjectiles(BattleGame * game, int elapsed);
