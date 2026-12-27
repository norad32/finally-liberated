#pragma once

#include "fl/battle/geometry.hpp"
#include "fl/runtime.hpp"

struct Battlefield;
struct Unit;
struct UnitView;

// Gives each member of a squad a random place on its tile.
void scatterSquadMembers(Battlefield & battlefield, const Unit & unit, CosmeticRandom random);

// Distance of a member from the middle of the tile, in pixels.
[[nodiscard]] Pixel memberOffset(const Unit & unit, const UnitView & unitView, int member);
