#pragma once

#include "fl/battle/limits.hpp"
#include <array>

struct Catalog;
struct Game;
struct Position;
struct Random;
struct Regiment;
struct Session;
struct Unit;

// Initial deployment and save restoration use the same unit setup and formation rules.
bool trainingCards(Session * session, const Catalog * catalog);
void makeSquad(Unit * unit, Random * rng);
void equipUnit(Unit * unit, Random * rng);
int unitFrame(const Unit * unit);
int detachmentExperience(const Session * session, int side, int detachment);
Position playerEdge(const Session * session, int side);
int deploymentCards(const Game * game,
                    const Regiment * enemy,
                    int budget,
                    std::array<int, map_limits::detachmentSlots> & indices);
