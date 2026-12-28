#include "fl/battle/transport.hpp"
#include "battle/board/travel_cost.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/buildings.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <cstdint>
#include <cstdlib>
#include <expected>

namespace
{

constexpr int transferStep = 5;
constexpr int approachDivisor = 6;
constexpr int approachSteps = approachDivisor - 1;
constexpr int percentScale = 100;
constexpr unsigned useMask = 15U;

/* The last passenger to embark disembarks first. Keep the order on the passengers so
   moving a staged Battlefield does not invalidate links, and loading sparse unit IDs needs no
   pointer fixup. */
Unit * lastPassenger(Battlefield & battlefield, const Unit & transport)
{
    Unit * last = nullptr;

    for (Unit & unit : battlefield.allUnits())
    {
        if (unit.transportId == transport.id && (unit.passengerOrder != 0) &&
            ((last == nullptr) || (unit.passengerOrder > last->passengerOrder)))
        {
            last = &unit;
        }
    }

    return last;
}

int nextPassengerOrder(Battlefield & battlefield, const Unit & transport)
{
    const Unit * last = lastPassenger(battlefield, transport);
    return (last != nullptr) ? last->passengerOrder + 1 : 1;
}

} // namespace

/* Reload rebuilds passenger order from the sprite list, which reverses construction order. */
bool restorePassengers(Battlefield & battlefield)
{
    for (int i = battlefield.count - 1; i >= 0; i--)
    {
        Unit & unit = battlefield.units.at(i);

        if (!unit.transportId)
        {
            continue;
        }

        int j = 0;

        while ((j < battlefield.count) && (battlefield.units.at(j).id != *unit.transportId))
        {
            j++;
        }

        if (j == battlefield.count)
        {
            return false;
        }

        const Unit & transport = battlefield.units.at(j);

        if ((&unit == &transport) || (transport.armyIndex != unit.armyIndex) ||
            ((transport.unitType->flags & unit_type_flag::transport) == 0U) || transport.transportId ||
            (unit.initialTransportMovementPoints < 0) ||
            (unit.initialTransportMovementPoints > 2 * transport.unitType->halfMovementRate))
        {
            return false;
        }

        unit.passengerOrder = nextPassengerOrder(battlefield, transport);

        if (unit.passengerOrder > static_cast<int8_t>(transport.unitType->transportCapacity))
        {
            return false;
        }

        unit.flags |= unit_flag::done;
    }

    return true;
}

namespace
{

/* Shorten the line by truncating each sixth first. The five parallel trajectories share a
   displacement but have their own SET frame delays. The squad leader alone owns the completion
   event. */
void transfer(const Battlefield & battlefield, Unit & unit, const Unit & transport, int facing)
{
    const bool embarking = unit.transportId.has_value();
    int x = unit.position.x * board::tilePixels;
    int y = groundY(battlefield.map, unit.position);

    if (embarking)
    {
        if (unit.arrived)
        {
            x = unit.squadMembers.at(board::squadLeader).x;
            y = unit.squadMembers.at(board::squadLeader).y;
        }
        else
        {
            const Pixel offset = memberOffset(unit, board::squadLeader);
            x += offset.x;
            y += offset.y;
        }
    }

    int tx = transport.position.x * board::tilePixels;
    int ty = groundY(battlefield.map, transport.position) - (embarking ? 0 : transport.altitude);
    tx = x + ((tx - x) / approachDivisor * approachSteps);
    ty = y + ((ty - y) / approachDivisor * approachSteps);
    unit.transferAction = board::standing(facing);
    unit.transferDx = embarking ? tx - x : x - tx;
    unit.transferDy = embarking ? ty - y : y - ty;
    const int distance = abs(unit.transferDx) > abs(unit.transferDy) ? abs(unit.transferDx) : abs(unit.transferDy);
    unit.arrived = unit.embarkedPose = unit.entrenched = false;

    for (int i = 0; i < board::squadMembers; i++)
    {
        const Pixel offset = memberOffset(unit, i);
        unit.squadMembers.at(i) = SquadMember{
            .x = (embarking ? x : tx) + offset.x,
            .y = (embarking ? y : ty) + offset.y,
            .endX = (embarking ? tx : x) + offset.x,
            .endY = (embarking ? ty : y) + offset.y,
            .action = unit.transferAction,
            .delay = 1,
            .wait = distance / transferStep,
            .walking = true,
        };
    }
}

void movePassenger(const Unit & unit, SquadMember & squadMember)
{
    /* Use the original slope and round the intercept separately, including for negative
       slopes. */
    const int dx = unit.transferDx;
    const int dy = unit.transferDy;

    if (abs(dx) >= abs(dy))
    {
        squadMember.x += dx < 0 ? -transferStep : transferStep;
        squadMember.y = squadMember.endY - (squadMember.endX * dy / dx) + (squadMember.x * dy / dx);
    }
    else
    {
        squadMember.y += dy < 0 ? -transferStep : transferStep;
        squadMember.x = squadMember.endX - (squadMember.endY * dx / dy) + (squadMember.y * dx / dy);
    }
}

} // namespace

void transferTick(BattleGame & game, Unit & unit, int elapsed)
{
    for (int i = 0; i < board::squadMembers; i++)
    {
        if (!unit.isAlive(i))
        {
            continue;
        }

        SquadMember & squadMember = unit.squadMembers.at(i);
        const auto & steps = squadMemberTiming(unit.timing, i).walk.at(board::facing(squadMember.action));
        squadMember.delay -= elapsed;

        while (squadMember.walking && (squadMember.delay <= 0))
        {
            if (squadMember.wait == 0)
            {
                squadMember.walking = false;
                break;
            }

            squadMember.wait--;
            movePassenger(unit, squadMember);

            if (squadMember.frame >= steps.count)
            {
                squadMember.frame = 0;
            }

            squadMember.delay += steps.steps.at(squadMember.frame++).ms + unit.squadMemberDelays.at(i);
        }
    }

    if (!unit.squadMembers.at(board::squadLeader).walking)
    {
        unit.transferAction = 0;

        for (SquadMember & squadMember : unit.squadMembers)
        {
            squadMember.walking = false;
        }

        if (unit.transportId)
        {
            unit.embarkedPose = true;
        }
        else
        {
            positionSquadMembers(game, unit);
        }
    }
}

std::expected<void, Rejection> embark(Battlefield & battlefield, Unit & unit, Unit & transport)
{
    if (((transport.unitType->flags & unit_type_flag::transport) == 0U) || (transport.armyIndex != unit.armyIndex) ||
        !unit.isSquad() || !unit.isActive() || !transport.isActive())
    {
        return std::unexpected{Rejection::NoTransport};
    }

    const int passengerOrder = nextPassengerOrder(battlefield, transport);

    if (passengerOrder > static_cast<int8_t>(transport.unitType->transportCapacity))
    {
        return std::unexpected{Rejection::TransportFull};
    }

    if (unit.movementPoints < 1)
    {
        return std::unexpected{Rejection::TooTired};
    }

    const Position position = unit.position;
    const Position c = transport.position;

    if (staggeredDistance(position, c) > 1)
    {
        return std::unexpected{Rejection::TooFar};
    }

    if (transport.isFlyer() && ((transport.altitude - transport.flightFloor) / board::elevationStep > 1))
    {
        return std::unexpected{Rejection::TransportAirborne};
    }

    unit.transportId = transport.id;
    unit.passengerOrder = passengerOrder;
    unit.initialTransportMovementPoints = static_cast<int16_t>(transport.movementPoints);
    unit.flags |= unit_flag::done | unit_flag::embarked;

    if (!battlefield.battle)
    {
        return {};
    }

    unit.movementPoints--;
    transfer(battlefield, unit, transport, tileDirection(position.x, position.y, c.x, c.y, 0));
    refreshBuildings(battlefield, c, c);
    return {};
}

bool disembark(Battlefield & battlefield, const Unit & transport)
{
    Unit * unit = lastPassenger(battlefield, transport);

    if ((unit == nullptr) || (transport.altitude / board::elevationStep > 1))
    {
        return false;
    }

    const Position position = transport.position;
    const int facing = board::facing(unitFrame(transport));
    const int rear = board::opposite(facing);
    const Position exit = board::adjacent(position, rear);

    /* The exit is behind the transport, but movement cost uses the original facing. A blocked
       exit still consumes the undo slot. */
    if ((exit.x <= 0) || (exit.y <= 0) || !canDisembark(battlefield, *unit, position, exit.x, exit.y, facing))
    {
        return true;
    }

    unit->position.x = exit.x;
    unit->position.y = exit.y;
    unit->route.goal = unit->position;
    unit->transportId.reset();
    unit->passengerOrder = 0;
    unit->flags =
        (unit->flags & ~(unit_flag::done | unit_flag::embarked | unit_flag::lineOfSightMask)) | binary::bit(unit->armyIndex);
    unit->reserved = unit->stripped = false;

    if (!battlefield.battle)
    {
        unit->flags |= unit_flag::done;
        return true;
    }

    updateLinesOfSight(battlefield, *unit);
    refreshBuildings(battlefield, unit->position, unit->position);
    transfer(battlefield, *unit, transport, rear);
    const int percent = (unit->initialTransportMovementPoints != 0)
                            ? percentScale * transport.movementPoints / unit->initialTransportMovementPoints
                            : 0;
    unit->movementPoints = unit->movementPoints * percent / percentScale;

    if (binary::masked(unit->shotsRemaining, useMask) > 1)
    {
        unit->shotsRemaining = 1;
    }

    return true;
}
