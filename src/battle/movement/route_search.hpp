#pragma once

#include "battle/movement/occupancy.hpp"

struct Battlefield;
struct Position;
struct Unit;

namespace routes
{

int search(Battlefield & battlefield, Unit & unit, int tx, int ty, bool reach, Occupancy mode);
bool backtrack(Battlefield & battlefield, Unit & unit, Position * goal);

} // namespace routes

void seekCover(Battlefield & battlefield, Unit & unit);
int routeCost(Battlefield & battlefield, Unit & unit, int x, int y, bool closeCombat);
int chooseStep(const Battlefield & battlefield, const Unit & unit, int x, int y, int preferred, bool project);
void encodeRoute(const Battlefield & battlefield, Unit & unit, bool project);
int findRoute(Battlefield & battlefield, Unit & unit, int x, int y, bool reach, bool project);
