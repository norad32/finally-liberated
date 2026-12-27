#pragma once

#include "battle/occupancy.hpp"

struct Position;
struct MatchState;
struct Unit;

namespace routes
{

int search(MatchState * session, Unit * unit, int tx, int ty, bool field, Occupancy mode);
bool backtrack(MatchState * session, Unit * unit, Position * goal);

} // namespace routes
