#pragma once

#include "fl/runtime.hpp"

struct Battlefield;
struct Unit;
struct UnitView;

void startWalk(Battlefield & battlefield, Unit & unit, CosmeticRandom random, bool second, int bank);
bool walkTick(Unit & unit, UnitView & unitView, int elapsed);
