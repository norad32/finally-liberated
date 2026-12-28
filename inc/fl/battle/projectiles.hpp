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
// Shots that missed fly on, but the battle no longer waits for them.
void releaseMisses(Battle & battle);
void advanceProjectiles(BattleGame & game, int elapsed);
