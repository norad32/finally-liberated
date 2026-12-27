#pragma once

#include "battle/movement/occupancy.hpp"

struct MatchState;
struct Position;
struct Unit;

namespace routes
{

int search(MatchState * session, Unit * unit, int tx, int ty, bool field, Occupancy mode);
bool backtrack(MatchState * session, Unit * unit, Position * goal);

} // namespace routes

void seekCover(MatchState * session, Unit * unit);
int routeCost(MatchState * session, Unit * unit, int x, int y, bool closeCombat);
int chooseStep(const MatchState * session, const Unit * unit, int x, int y, int preferred, bool project);
void encodeRoute(const MatchState * session, Unit * unit, bool project);
int findRoute(MatchState * session, Unit * unit, int x, int y, bool field, bool project);
