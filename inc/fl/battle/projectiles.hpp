#pragma once

#include "fl/battle/geometry.hpp"

struct BattleGame;
struct Projectile;

struct FlightPoint
{
    Pixel point;
    int height{};
};

[[nodiscard]] FlightPoint projectilePosition(const Projectile & projectile, int frame);
void advanceProjectiles(BattleGame & game, int elapsed);
