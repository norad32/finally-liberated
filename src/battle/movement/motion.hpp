#pragma once

#include "fl/runtime.hpp"

struct MatchState;
struct Unit;
struct UnitView;

void startWalk(MatchState * session, Unit * unit, CosmeticRandom random, bool second, int bank);
bool walkTick(Unit * unit, UnitView & unitView, int elapsed);
