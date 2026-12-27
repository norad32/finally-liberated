#pragma once

#include "fl/runtime.hpp"

struct Unit;

// Initial deployment and save restoration use the same unit setup and formation rules.
void makeSquad(Unit & unit, CosmeticRandom random);
void equipUnit(Unit & unit, Dice dice);
