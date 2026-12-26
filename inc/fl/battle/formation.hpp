#pragma once

#include "fl/battle/limits.hpp"
#include "fl/runtime.hpp"
#include <array>

struct Catalog;
struct Game;
struct Position;
struct Regiment;
struct Session;
struct Unit;

// Initial deployment and save restoration use the same unit setup and formation rules.
bool presetCards(Session * session, const Catalog * catalog);
void makeSquad(Unit * unit, CosmeticRandom random);
void equipUnit(Unit * unit, Dice dice);
int unitFrame(const Unit * unit);
int detachmentExperience(const Session * session, int side, int detachment);
Position playerEdge(const Session * session, int side);
int deploymentCards(const Game * game,
                    const Regiment * enemy,
                    int budget,
                    std::array<int, map_limits::detachmentSlots> & indices);
