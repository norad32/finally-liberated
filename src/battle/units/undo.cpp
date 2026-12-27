#include "battle/units/undo.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/unit.hpp"

void cancelUndo(MatchState & session)
{
    for (Unit & unit : session.allUnits())
    {
        unit.undo.valid = false;
    }
}
