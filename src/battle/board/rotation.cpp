#include "battle/board/rotation.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"

/* Facing holds the requested direction while the SET action rotates one octant at a time.
   Ties at four octants are directional. */
int nextHeading(int heading, int goal)
{
    const int delta = heading - goal;
    const int step = (delta < 4) && ((delta <= -4) || (delta > 0)) ? -1 : 1;
    return binary::masked((heading + step), board::directionMask);
}

bool rotateUnit(Unit & unit, int direction, bool moving)
{
    Route & route = unit.route;
    const int heading = route.rotating ? route.heading : board::heading(unit.position.facing);
    const int delta = heading - direction;
    unit.position.facing = board::withHeading(moving ? board::advancing : unit.position.facing, direction);
    route.rotating = delta != 0;

    if (delta == 0)
    {
        return false;
    }

    if (unit.unitType->isWide())
    {
        unit.stripped = unit.unmarkedRotation = false;
    }

    route.heading = nextHeading(heading, direction);
    route.active = moving;
    return true;
}
