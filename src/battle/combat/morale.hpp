#pragma once

#include "fl/runtime.hpp"

struct MatchState;

void checkSuppression(MatchState & session, Dice dice, int side, int detachment);
