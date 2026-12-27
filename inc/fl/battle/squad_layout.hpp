#pragma once

#include "fl/runtime.hpp"

struct MatchState;
struct Unit;
struct UnitView;

// Gives each member of a squad a random place on its tile.
void scatterSquadMembers(MatchState & session, const Unit & unit, CosmeticRandom random);

// Distance of a member from the middle of the tile, in pixels.
void memberOffset(const Unit & unit, const UnitView & unitView, int k, int * x, int * y);
