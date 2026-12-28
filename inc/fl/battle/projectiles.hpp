#pragma once

#include "fl/battle/geometry.hpp"

struct Battle;
struct BattleGame;
struct Flight;

struct FlightPoint
{
    Pixel point;
    int height{};
};

[[nodiscard]] FlightPoint projectilePosition(const Flight & flight, int frame);
void releaseMisses(Battle & battle);
void advanceProjectiles(BattleGame & game, int elapsed);
