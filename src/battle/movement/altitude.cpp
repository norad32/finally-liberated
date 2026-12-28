#include "battle/movement/altitude.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/reader.hpp"

/* The logical height changes immediately. Both layers retain the original height until
   the first SET step. */
bool adjustFlight(BattleGame & game, Unit & unit, int change)
{
    Battlefield & battlefield = game.battlefield;
    const Tile * tile = mapTile(battlefield.map, unit.position.x, unit.position.y);
    const int goal = unit.altitude + change;

    if (!unit.isFlyer() || (tile == nullptr) || (change == 0) || ((change % board::elevationStep) != 0) ||
        (goal >= board::cruiseAltitude) || ((change < 0) && (goal <= binary::masked(tile->feature, board::heightMask))))
    {
        return false;
    }

    unit.flightStart = unit.altitude;
    unit.flightFloor = binary::masked(tile->feature, board::heightMask);

    unit.flightDelta = change;
    unit.flightDelay = 0;
    unit.altitude = goal;
    game.events(battle_event::AltitudeChanged{.unitIndex = battlefield.unitIndex(unit), .change = change});
    battlefield.battle->activity.move();
    return true;
}
