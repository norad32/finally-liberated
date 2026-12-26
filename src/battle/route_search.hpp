#pragma once

#include "battle/occupancy.hpp"

struct Position;
struct Session;
struct Unit;

namespace routes
{

int search(Session * session, Unit * unit, int tx, int ty, bool field, Occupancy mode);
bool backtrack(Session * session, Unit * unit, Position * goal);

} // namespace routes
