#include "fl/battle/formation.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstdint>
#include <utility>

namespace
{

constexpr int spriteChoices = 10;

} // namespace

void makeSquad(Unit & unit, CosmeticRandom random)
{
    int lowest = 0;
    const int otherSquadMembers = squadSize(*unit.unitType) - 1;

    for (int i = 0; i < otherSquadMembers; i++)
    {
        unit.squadMemberDelays.at(i) = 1 + (random.draw("roll_sprite:1") % spriteChoices);

        if (unit.squadMemberDelays.at(i) < unit.squadMemberDelays.at(lowest))
        {
            lowest = i;
        }
    }

    unit.squadMemberDelays.at(board::squadLeader) = 1 + (random.draw("roll_sprite:1") % spriteChoices);

    if (unit.squadMemberDelays.at(board::squadLeader) <= unit.squadMemberDelays.at(lowest))
    {
        return;
    }

    const uint8_t best = unit.squadMemberDelays.at(lowest);
    unit.squadMemberDelays.at(lowest) = unit.squadMemberDelays.at(board::squadLeader);
    unit.squadMemberDelays.at(board::squadLeader) = best;
}

/* A negative capacity is a base plus a seeded D6. Only Titans own a mutable copy of the
   weapon banks. */
void equipUnit(Unit & unit, Dice dice)
{
    const UnitType * unitType = unit.unitType;
    const UnitClass unitClass = unitType->unitClass();

    if (unitClass == UnitClass::Flyer)
    {
        unit.flags |= unit_flag::flyer;
    }

    if ((unitClass != UnitClass::Walker) && (unitClass != UnitClass::SuperHeavy) && (unitClass != UnitClass::Titan))
    {
        return;
    }

    unit.flags |= unit_flag::shielded;
    unit.capacity = binary::signExtend(unitType->capacity);

    if (unit.capacity < 0)
    {
        const char * site = unitClass == UnitClass::Titan ? "make_titan:1" : "make_shielded:1";
        unit.capacity = 1 - unit.capacity + (dice.roll(site) % board::dieSides);
    }

    if (unitClass != UnitClass::Titan)
    {
        return;
    }

    unit.flags |= unit_flag::titan;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if (unitType->weapon.at(i) != nullptr)
        {
            unit.weaponSlots.at(i) = unitType->weapon.at(i);
        }

        unit.quantity.at(i) = binary::signExtend(unitType->weaponsInSlot.at(i));
    }
}
