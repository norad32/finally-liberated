#include "battle/board/rotation.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"

/* Facing holds the requested direction while the SET action rotates one octant at a time.
   Ties at four octants are directional. */
int nextFacing(int facing, int goal)
{
    const int delta = facing - goal;
    const int step = (delta < 4) && ((delta <= -4) || (delta > 0)) ? -1 : 1;
    return binary::masked((facing + step), board::directionMask);
}

bool rotateUnit(Unit & unit, int direction, bool moving)
{
    Route & route = unit.route;
    const int facing = route.rotating ? route.facing : board::facing(unit.position.facing);
    const int delta = facing - direction;
    unit.position.facing = board::withFacing(moving ? board::advancing : unit.position.facing, direction);
    route.rotating = delta != 0;

    if (delta == 0)
    {
        return false;
    }

    if (unit.unitType->isWide())
    {
        unit.stripped = unit.unmarkedRotation = false;
    }

    route.facing = nextFacing(facing, direction);
    route.active = moving;
    return true;
}
