#pragma once

#include "fl/battle/effects.hpp"

struct Game;

void projectilePosition(const Projectile * projectile, int frame, int * x, int * y, int * z);
bool advanceDrop(const Unit * unit, Projectile * projectile, int elapsed);
void advanceProjectiles(Game * game, int elapsed);
