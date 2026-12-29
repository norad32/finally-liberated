#pragma once

#include "fl/battle/geometry.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"

struct BattleGame;
struct Unit;

void positionSquadMembers(Unit & unit, CosmeticRandom random);
void positionSquadMembers(BattleGame & game, Unit & unit);

[[nodiscard]] Pixel memberOffset(const Unit & unit, int squadMember);

/* Mounted pairs share the five-slot squad layout with infantry, but allocate only the
   first squad member and the squad leader. */
inline int squadSize(const UnitType & unitType)
{
    if (unitType.isInfantry())
    {
        return board::squadMembers;
    }

    return unitType.isSquad() ? 2 : 1;
}
