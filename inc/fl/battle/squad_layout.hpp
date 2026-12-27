#pragma once

#include "fl/battle/geometry.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"

struct Battlefield;
struct Unit;
struct UnitView;

// Gives each member of a squad a random place on its tile.
void scatterSquadMembers(Battlefield & battlefield, const Unit & unit, CosmeticRandom random);

// Distance of a member from the middle of the tile, in pixels.
[[nodiscard]] Pixel memberOffset(const Unit & unit, const UnitView & unitView, int member);

/* Mounted pairs share the five-slot squad layout with infantry, but allocate only the
   first child and the leader. */
inline int squadSize(const UnitType & unitType)
{
    if (unitType.isInfantry())
    {
        return board::squadMembers;
    }

    return unitType.isSquad() ? 2 : 1;
}
