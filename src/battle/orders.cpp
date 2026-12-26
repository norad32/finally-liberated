#include "battle/occupancy.hpp"
#include "battle/route_search.hpp"
#include "battle/step.hpp"
#include "battle/travel_cost.hpp"
#include "battle/view.hpp"
#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/ui/unit_view.hpp"
#include <cstring>
#include <utility>

namespace order_rules
{

constexpr int markerHoldMs = 300;

} // namespace order_rules

void chargeTarget(Game * game, Unit * attacker, const Unit * target)
{
    Session * session = &game->session;
    attacker->target = session->unitIndex(target);
    // The unit keeps its own tile as its goal until it finds a way to the target.
    // The last path is part of the save, so it stays until a new one is found.
    const auto runs = attacker->route.runs;
    attacker->route = Route{.goal = attacker->position, .charging = true};
    attacker->route.runs = runs;
    session->battleView->panel_direction = board::heading(attacker->position.facing);
    session->battleView->charge_origin = attacker->position;
    attacker->position.facing = board::withHeading(board::charging, board::heading(attacker->position.facing));
    session->action_mode = 1;
    session->moveInFormation = false;
    session->battle->pending = field_action::moving;

    if (session->turn == session->owner)
    {
        routes::reachedContact(game, attacker);
    }
}

namespace
{

bool canAffordStep(const Session & session, const Unit & unit)
{
    if (unit.route.count == 0)
    {
        return true;
    }

    const int direction = unit.route.runs.front().direction;
    const int cost = stepCost(&session, &unit, unit.position.x, unit.position.y, direction, true);
    return (cost <= unit.movement) || (cost >= route_flag::blocked);
}

void leaveHalfTurned(Unit & unit, int heading)
{
    const int goal = board::heading(unit.position.facing);
    unit.position.facing = board::withHeading(board::advancing, goal);

    if (((unit.flags & unit_flag::squad) != 0U) && (goal != heading))
    {
        unit.route.heading = heading;
        unit.route.turning = true;
    }
}

} // namespace

bool aiMove(Game * game, Unit * unit, int x, int y)
{
    Session * session = &game->session;

    if (game->observeRoute != nullptr)
    {
        game->observeRoute("rank_move:1", std::to_underlying(unit->id), x, y);
    }

    unit->route = Route{.goal = {.x = x, .y = y, .facing = 0}};
    unit->stripped = true;

    if (routes::search(session, unit, x, y, false, Occupancy::Penalize) == 0)
    {
        routes::stop(game, unit);
        return false;
    }

    encodeRoute(session, unit, false);
    session->action_mode = 1;
    const int heading = board::heading(unit->position.facing);
    const bool affordable = canAffordStep(*session, *unit);

    /* Keep the destination even if movement must wait for the gunner's recoil to finish. */
    if (unit->recoil == 0)
    {
        routes::followAi(game, unit);
    }

    // The search can underrate the first step. The order then ends at once, with the unit only
    // half turned.
    if (!affordable && (unit->recoil == 0))
    {
        leaveHalfTurned(*unit, heading);
        return true;
    }

    /* Reselect the mover only after routing. A lingering blast can clear the selection during
       the tile scan, and synchronous Snap Fire can take over the phase on arrival. */
    if (session->battle->pending == 0)
    {
        session->selected = session->unitIndex(unit);
        session->battle->no_selection = false;
        session->battle->pending = field_action::moving;
    }

    return true;
}

void startWithdrawal(Game * game, Unit * unit, Position goal)
{
    unit->route = Route{.goal = goal};
    unit->stripped = true;

    if (findRoute(&game->session, unit, goal.x, goal.y, false, false) > 1)
    {
        routes::beginStep(game, unit);
    }
    else
    {
        routes::stop(game, unit);
    }
}

namespace
{

void orderUnit(Game * game, const Unit * lead, Unit * f, bool & failedSearch)
{
    Session * session = &game->session;

    if (((f->flags & unit_flag::inactive) != 0U) ||
        ((f != lead) && (!session->moveInFormation || !routes::sameDetachment(f, lead))))
    {
        return;
    }

    const Position goal = f->route.goal;

    if (game->observeRoute != nullptr)
    {
        game->observeRoute(
            session->moveInFormation ? "route_group:1" : "battle_input:1", std::to_underlying(f->id), goal.x, goal.y);
    }

    /* A route search restores just the occupant bits at its origin.
       The next formation search re-marks the other moving units. */
    for (int j = 0; session->moveInFormation && (j < session->count); j++)
    {
        if (routes::sameDetachment(f, &session->units.at(j)) && ((session->units.at(j).flags & unit_flag::inTransit) != 0U))
        {
            session->units.at(j).stripped = false;
        }
    }

    f->stripped = true;
    memset(f->route.runs.data(), 0, sizeof f->route.runs);

    if (findRoute(session, f, goal.x, goal.y, false, true) <= 1)
    {
        f->route.goal = f->position;

        if (f == lead)
        {
            failedSearch = true;
        }

        return;
    }

    const Undo prior = {
        .position = f->position,
        .movement = f->movement,
        .uses = f->uses,
        .flags = f->flags,
        .valid = true,
    };
    const int left = session->left;
    const int top = session->top;

    if (routes::beginStep(game, f))
    {
        /* The pan repaints the old channels before the pose changes and the marker departs. */
        const bool panned = (left != session->left) || (top != session->top);

        if (panned && (f == lead))
        {
            session->battle->turn_pending = true;
        }

        session->viewOf(*f).pose_pending = !panned && ((f->flags & unit_flag::aircraft) == 0U);
        f->undo = prior;
        session->battle->pending = field_action::moving;
    }
}

} // namespace

bool issueOrder(Game * game, int x, int y)
{
    Session * session = &game->session;
    Unit * lead = &session->units.at(session->selected);
    const int dx = x - lead->position.x;
    const int dy = y - lead->position.y;

    if ((session->battle->pending != 0) || (lead->movement == 0) || lead->covered || (mapCell(&session->map, x, y) == nullptr))
    {
        return false;
    }

    const int direction = lead->route.turning ? lead->route.heading : board::heading(lead->position.facing);
    /* A pan can repaint the old channels before the new formation scatters and its animation
       clocks reset. */
    memcpy(session->battleView->pre_pan_frame.data(), session->viewOf(*lead).pose_frame.data(), sizeof(UnitView::pose_frame));
    bool failedSearch = false;
    lead->route.goal = Position{.x = x, .y = y, .facing = lead->position.facing};

    for (int i = 0; session->moveInFormation && (i < session->count); i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit == lead) || !routes::sameDetachment(unit, lead) || ((unit->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        Position goal = {.x = unit->position.x + dx, .y = unit->position.y + dy, .facing = unit->position.facing};

        if ((routes::search(session, unit, goal.x, goal.y, false, Occupancy::Project) == 0) &&
            !routes::backtrack(session, unit, &goal))
        {
            goal = lead->route.goal;

            if (!routes::backtrack(session, unit, &goal))
            {
                continue;
            }
        }

        unit->route.goal = goal;
    }

    for (int i = 0; i < session->count; i++)
    {
        orderUnit(game, lead, &session->units.at(i), failedSearch);
    }

    /* A failed search returns zero, unlike a spent route (-1). The next phase poll reattaches
       the marker even though no movement or undo slot was committed. */
    if (session->battle->pending != 0)
    {
        session->action_mode = 1;
    }
    else if (failedSearch)
    {
        session->battle->pending = field_action::moving;
    }

    if (session->battle->pending != 0)
    {
        session->battleView->passengerPanelUnit = 0;
        battle_view::clearSelectionMarker(game);
        session->battleView->panel_direction = session->moveInFormation ? board::heading(unitFrame(lead)) : direction;

        /* The viewport may pan immediately, before the turning SET
           installs its first channel. Keep the previous air pose until then. */
        if ((lead->flags & unit_flag::aircraft) != 0U)
        {
            session->battle->turn_pending = true;
        }

        session->battleView->marker_dx = session->battleView->marker_dy = session->battleView->marker_dz = 0;
    }

    return session->battle->pending != 0;
}

/* The logical height changes immediately. Both channels retain the original height until
   the first SET step. */
bool adjustFlight(Session * session, Unit * unit, int change)
{
    const Cell * cell = mapCell(&session->map, unit->position.x, unit->position.y);
    const int goal = unit->altitude + change;

    if (((unit->flags & unit_flag::aircraft) == 0U) || (cell == nullptr) || (change == 0) ||
        ((change % board::elevationStep) != 0) || (goal >= board::cruiseAltitude) ||
        ((change < 0) && (goal <= binary::masked(cell->feature, board::heightMask))))
    {
        return false;
    }

    unit->flight_start = unit->altitude;
    unit->flight_floor = binary::masked(cell->feature, board::heightMask);

    /* The marker stays at its original center until attachment records the offset from the
       aircraft's new anchor. */
    if (!unit->route.active && (session->battle->marker_time < order_rules::markerHoldMs))
    {
        session->battleView->marker_dy += change - (change > 0 ? 1 : -1);
    }

    /* Apply the parent's altitude change to every loaded channel, including the secondary
       marker arrows. */
    if (!unit->route.active)
    {
        session->battleView->marker_dz += change;
    }

    unit->flight_delta = change;
    unit->flight_delay = 0;
    unit->altitude = goal;
    session->battleView->panel_direction = board::heading(unit->position.facing);
    session->battle->pending = field_action::moving;
    return true;
}

void undoOrder(Game * game)
{
    Session * session = &game->session;
    const Unit * lead = &session->units.at(session->selected);

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if (!unit->undo.valid || ((unit != lead) && (!session->moveInFormation || !routes::sameDetachment(unit, lead))))
        {
            continue;
        }

        const Position old = unit->position;
        unit->position = unit->undo.position;
        unit->movement = unit->undo.movement;
        unit->uses = unit->undo.uses;
        unit->flags = unit->undo.flags;
        unit->undo.valid = false;
        routes::stop(game, unit);
        scatterSquadMembers(game->session, *unit, CosmeticRandom{game->rng});

        if ((unit == lead) && unit->arrived && (session->battle->marker_time >= marker_state::markerDurationMs))
        {
            /* The follow marker is attached relative to the leader's
               rounded pixel anchor, not relative to the cell. */
            int dx{};
            int dy{};
            memberOffset(*unit, session->viewOf(*unit), 4, &dx, &dy);
            session->battleView->marker_dx += dx - (unit->members.at(4).x - (old.x * board::tilePixels));
            session->battleView->marker_dy += dy - (unit->members.at(4).y - (old.y * board::tilePixels) -
                                                    ((binary::parity(old.x) == 0) ? board::elevationStep : 0));
        }

        unit->arrived = unit->reserved = unit->stripped = false;
        session->viewOf(*unit).pose_pending = true;
    }

    session->battleView->refresh_hint = true;
    refreshSelection(session);
}
