#pragma once

#include "fl/runtime.hpp"

struct Position;
struct Battlefield;
struct Unit;

// Initial deployment and save restoration use the same unit setup and formation rules.
void makeSquad(Unit & unit, CosmeticRandom random);
void equipUnit(Unit & unit, Dice dice);
int unitFrame(const Unit & unit);
int detachmentExperience(const Battlefield & battlefield, int side, int detachment);
Position armyEdge(const Battlefield & battlefield, int side);
