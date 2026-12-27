#include "battle/units/undo.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/unit.hpp"
#include <cstddef>
#include <span>

void cancelUndo(MatchState & session)
{
    for (Unit & unit : std::span{session.units}.first(static_cast<size_t>(session.count)))
    {
        unit.undo.valid = false;
    }
}
