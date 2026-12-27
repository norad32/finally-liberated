#pragma once

#include "fl/runtime.hpp"

struct Position;
struct MatchState;
struct Unit;

// Initial deployment and save restoration use the same unit setup and formation rules.
void makeSquad(Unit * unit, CosmeticRandom random);
void equipUnit(Unit * unit, Dice dice);
int unitFrame(const Unit * unit);
int detachmentExperience(const MatchState * session, int side, int detachment);
Position playerEdge(const MatchState * session, int side);
