#pragma once

#include "fl/battle.hpp"
#include "fl/battle/unit.hpp"
#include <cstdint>

struct MatchState;

Position ringCell(Position center, int parity, int i);
bool inContact(const Unit * a, const Unit * t);
const Unit * routeBlocker(const MatchState * session, const Unit * movingUnit, int x, int y);
uint32_t occupancyAt(const Unit * unit, int x, int y, bool project, int viewer);
void retainFootprint(MatchState * session, Unit * unit, int direction);
bool canLand(const MatchState * session, const Unit * unit, int x, int y, int direction);
