#include "fl/battle/formation.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstdint>
#include <utility>

namespace
{

constexpr int spriteChoices = 10;

} // namespace

/* The member with the lowest delay gets the leader slot. */
void makeSquad(Unit & unit, CosmeticRandom random)
{
    int lowest = 0;
    const int children = squadSize(*unit.unitType) - 1;

    for (int i = 0; i < children; i++)
    {
        unit.memberDelays.at(i) = 1 + (random.draw("roll_sprite:1") % spriteChoices);

        if (unit.memberDelays.at(i) < unit.memberDelays.at(lowest))
        {
            lowest = i;
        }
    }

    unit.memberDelays.at(board::leader) = 1 + (random.draw("roll_sprite:1") % spriteChoices);

    if (unit.memberDelays.at(board::leader) <= unit.memberDelays.at(lowest))
    {
        return;
    }

    const uint8_t best = unit.memberDelays.at(lowest);
    unit.memberDelays.at(lowest) = unit.memberDelays.at(board::leader);
    unit.memberDelays.at(board::leader) = best;
}

/* A negative capacity is a base plus a seeded D6. Only Titans own a mutable copy of the
   weapon banks. */
void equipUnit(Unit & unit, Dice dice)
{
    const UnitType * unitType = unit.unitType;
    const UnitClass unitClass = unitType->unitClass();

    if (unitClass == UnitClass::Aircraft)
    {
        unit.flags |= unit_flag::aircraft;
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
            unit.mounted.at(i) = unitType->weapon.at(i);
        }

        unit.quantity.at(i) = binary::signExtend(unitType->first.at(i));
    }
}
