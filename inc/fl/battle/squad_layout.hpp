#pragma once

#include "fl/battle/geometry.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"

struct BattleGame;
struct Unit;

void scatterSquadMembers(Unit & unit, CosmeticRandom random);
void scatterSquadMembers(BattleGame & game, Unit & unit);

[[nodiscard]] Pixel memberOffset(const Unit & unit, int member);

/* Mounted pairs share the five-slot squad layout with infantry, but allocate only the
   first child and the squad leader. */
inline int squadSize(const UnitType & unitType)
{
    if (unitType.isInfantry())
    {
        return board::squadMembers;
    }

    return unitType.isSquad() ? 2 : 1;
}
