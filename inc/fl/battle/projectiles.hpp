#pragma once

#include "fl/battle/geometry.hpp"

struct BattleGame;
struct Flight;

struct FlightPoint
{
    Pixel point;
    int height{};
};

[[nodiscard]] FlightPoint projectilePosition(const Flight & flight, int frame);
void advanceProjectiles(BattleGame & game, int elapsed);
