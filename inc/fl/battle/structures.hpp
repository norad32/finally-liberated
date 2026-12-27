#pragma once

#include "fl/battle.hpp"

struct MatchState;

void refreshStructures(MatchState * s, Position from, Position position);
// Returns true if a structure has to be drawn differently.
bool checkStructures(MatchState * s);
