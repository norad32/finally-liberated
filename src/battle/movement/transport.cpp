#include "fl/battle/transport.hpp"
#include "battle/map/structures.hpp"
#include "battle/movement/transport.hpp"
#include "battle/movement/travel_cost.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/structures.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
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
   moving a staged MatchState does not invalidate links, and loading sparse unit IDs needs no
   pointer fixup. */
Unit * lastPassenger(MatchState * session, const Unit * transport)
{
    Unit * last = nullptr;

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if (unit->transportId == transport->id && (unit->passengerOrder != 0) &&
            ((last == nullptr) || (unit->passengerOrder > last->passengerOrder)))
        {
            last = unit;
        }
    }

    return last;
}

int nextPassengerOrder(MatchState * session, const Unit * transport)
{
    const Unit * last = lastPassenger(session, transport);
    return (last != nullptr) ? last->passengerOrder + 1 : 1;
}

} // namespace

/* Reload rebuilds passenger order from the sprite list, which reverses construction order. */
bool restorePassengers(MatchState * session)
{
    for (int i = session->count - 1; i >= 0; i--)
    {
        Unit * unit = &session->units.at(i);

        if (!unit->transportId)
        {
            continue;
        }

        int j = 0;

        while ((j < session->count) && (session->units.at(j).id != *unit->transportId))
        {
            j++;
        }

        if (j == session->count)
        {
            return false;
        }

        const Unit * transport = &session->units.at(j);

        if ((unit == transport) || (transport->side != unit->side) ||
            ((transport->unitType->flags & unit_type_flag::transport) == 0U) || transport->transportId ||
            (unit->transportMovementBudget < 0) || (unit->transportMovementBudget > 2 * transport->unitType->speed))
        {
            return false;
        }

        unit->passengerOrder = nextPassengerOrder(session, transport);

        if (unit->passengerOrder > static_cast<int8_t>(transport->unitType->category))
        {
            return false;
        }

        unit->flags |= unit_flag::cargo;
    }

    return true;
}

namespace
{

/* Shorten the line by truncating each sixth first. The five parallel trajectories share a
   displacement but have their own SET frame delays. The leader alone owns the completion
   event. */
void transfer(const MatchState * session, Unit * unit, const Unit * transport, int direction)
{
    const bool boarding = unit->transportId.has_value();
    int x = unit->position.x * board::tilePixels;
    int y = groundY(&session->map, unit->position);

    if (boarding)
    {
        if (unit->arrived)
        {
            x = unit->members.at(4).x;
            y = unit->members.at(4).y;
        }
        else
        {
            int dx{};
            int dy{};
            memberOffset(*unit, session->viewOf(*unit), 4, &dx, &dy);
            x += dx;
            y += dy;
        }
    }

    int tx = transport->position.x * board::tilePixels;
    int ty = groundY(&session->map, transport->position) - (boarding ? 0 : transport->altitude);
    tx = x + ((tx - x) / approachDivisor * approachSteps);
    ty = y + ((ty - y) / approachDivisor * approachSteps);
    unit->transfer_action = board::standing(direction);
    unit->transfer_dx = boarding ? tx - x : x - tx;
    unit->transfer_dy = boarding ? ty - y : y - ty;
    const int distance = abs(unit->transfer_dx) > abs(unit->transfer_dy) ? abs(unit->transfer_dx) : abs(unit->transfer_dy);
    unit->arrived = unit->embarked_pose = false;

    for (int i = 0; i < board::squadMembers; i++)
    {
        int dx{};
        int dy{};
        memberOffset(*unit, session->viewOf(*unit), i, &dx, &dy);
        unit->members.at(i) = Member{
            .x = (boarding ? x : tx) + dx,
            .y = (boarding ? y : ty) + dy,
            .end_x = (boarding ? tx : x) + dx,
            .end_y = (boarding ? ty : y) + dy,
            .action = unit->transfer_action,
            .delay = 1,
            .wait = distance / transferStep,
            .walking = true,
        };
    }
}

void movePassenger(const Unit * unit, Member * member)
{
    /* Use the original slope and round the intercept separately, including for negative
       slopes. */
    const int dx = unit->transfer_dx;
    const int dy = unit->transfer_dy;

    if (abs(dx) >= abs(dy))
    {
        member->x += dx < 0 ? -transferStep : transferStep;
        member->y = member->end_y - (member->end_x * dy / dx) + (member->x * dy / dx);
    }
    else
    {
        member->y += dy < 0 ? -transferStep : transferStep;
        member->x = member->end_x - (member->end_y * dx / dy) + (member->y * dx / dy);
    }
}

} // namespace

void transferTick(BattleGame * game, Unit * unit, int elapsed)
{
    for (int i = 0; i < board::squadMembers; i++)
    {
        if (!unit->isAlive(i))
        {
            continue;
        }

        Member * member = &unit->members.at(i);
        const auto & steps = memberTiming(unit->timing, i).walk.at(board::heading(member->action));
        member->delay -= elapsed;

        while (member->walking && (member->delay <= 0))
        {
            if (member->wait == 0)
            {
                member->walking = false;
                break;
            }

            member->wait--;
            movePassenger(unit, member);

            if (member->frame >= steps.count)
            {
                member->frame = 0;
            }

            member->delay += steps.steps.at(member->frame++).ms + unit->memberDelays.at(i);
        }
    }

    if (!unit->members.at(4).walking)
    {
        unit->transfer_action = 0;

        for (Member & member : unit->members)
        {
            member.walking = false;
        }

        if (unit->transportId)
        {
            unit->embarked_pose = true;
        }
        else
        {
            scatterSquadMembers(game->session, *unit, CosmeticRandom{game->rng});
        }
    }
}

std::expected<void, Rejection> embark(MatchState * session, Unit * unit, Unit * transport)
{
    if (((transport->unitType->flags & unit_type_flag::transport) == 0U) || (transport->side != unit->side) ||
        ((unit->flags & unit_flag::squad) == 0U) || ((unit->flags & unit_flag::inactive) != 0U) ||
        ((transport->flags & unit_flag::inactive) != 0U))
    {
        return std::unexpected{Rejection::NoTransport};
    }

    const int passengerOrder = nextPassengerOrder(session, transport);

    if (passengerOrder > static_cast<int8_t>(transport->unitType->category))
    {
        return std::unexpected{Rejection::TransportFull};
    }

    if (unit->movement < 1)
    {
        return std::unexpected{Rejection::TooTired};
    }

    const Position position = unit->position;
    const Position c = transport->position;

    if (staggeredDistance(position.x, position.y, c.x, c.y) > 1)
    {
        return std::unexpected{Rejection::TooFar};
    }

    if (((transport->flags & unit_flag::aircraft) != 0U) &&
        ((transport->altitude - transport->flight_floor) / board::elevationStep > 1))
    {
        return std::unexpected{Rejection::TransportAirborne};
    }

    unit->transportId = transport->id;
    unit->passengerOrder = passengerOrder;
    unit->transportMovementBudget = static_cast<int16_t>(transport->movement);
    unit->flags |= unit_flag::cargo | unit_flag::embarked;

    if (!session->battle)
    {
        return {};
    }

    unit->movement--;
    transfer(session, unit, transport, tileDirection(position.x, position.y, c.x, c.y, 0));
    refreshStructures(session, c, c);
    return {};
}

bool disembark(MatchState * session, const Unit * transport)
{
    Unit * unit = lastPassenger(session, transport);

    if ((unit == nullptr) || (transport->altitude / board::elevationStep > 1))
    {
        return false;
    }

    const Position position = transport->position;
    const int facing = board::heading(unitFrame(transport));
    const int rear = board::opposite(facing);
    const Position exit = board::adjacent(position, rear);

    /* The exit is behind the transport, but movement cost uses the original heading. A blocked
       exit still consumes the undo slot. */
    if ((exit.x <= 0) || (exit.y <= 0) || !canDisembark(session, unit, position, exit.x, exit.y, facing))
    {
        return true;
    }

    unit->position.x = exit.x;
    unit->position.y = exit.y;
    unit->route.goal = unit->position;
    unit->transportId.reset();
    unit->passengerOrder = 0;
    unit->flags = (unit->flags & ~(unit_flag::cargo | unit_flag::embarked | unit_flag::seenMask)) | binary::bit(unit->side);
    unit->reserved = unit->stripped = false;

    if (!session->battle)
    {
        unit->flags |= unit_flag::cargo;
        return true;
    }

    scanVisibility(session, unit);
    refreshStructures(session, unit->position, unit->position);
    transfer(session, unit, transport, rear);
    const int percent =
        (unit->transportMovementBudget != 0) ? percentScale * transport->movement / unit->transportMovementBudget : 0;
    unit->movement = unit->movement * percent / percentScale;

    if (binary::masked(unit->uses, useMask) > 1)
    {
        unit->uses = 1;
    }

    return true;
}
