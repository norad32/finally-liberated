#include "battle/units/undo.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/unit.hpp"

void cancelUndo(Battlefield & battlefield)
{
    for (Unit & unit : battlefield.allUnits())
    {
        unit.undo.valid = false;
    }
}
