#include "fl/battle_view/markers.hpp"
#include "battle_view/view.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/ui/battle_view.hpp"
#include <algorithm>
#include <utility>
#include <variant>

namespace
{

// The redrawn map shows with the next tick.
void redrawMap(const Session & session, bool rangeChanged)
{
    BattleView & view = *session.battleView;

    if (rangeChanged)
    {
        view.terrain_dirty = view.repaint = true;
    }

    view.redraw_due |= session.map.stale;
}

template <typename Unseen>
void mark(const Game & /*game*/, const Unseen & /*event*/)
{
}

// The compass follows whenever a unit of the selected detachment starts a step.
void mark(const Game & game, const battle_event::MotionStarted & event)
{
    const Session & session = game.session;

    if ((session.turn != session.viewer) || (session.selected < 0))
    {
        return;
    }

    const Unit & selected = session.units.at(session.selected);

    if (sameDetachment(session.units.at(event.unitIndex), selected))
    {
        session.battleView->panel_direction = board::heading(unitFrame(selected));
    }
}

void mark(const Game & game, const battle_event::ChargeOrdered & event)
{
    const Position from = game.session.units.at(event.unitIndex).position;
    game.session.battleView->panel_direction = board::heading(from.facing);
    game.session.battleView->charge_origin = from;
}

// The view may pan and show the old poses before the new order resets them.
void mark(const Game & game, const battle_event::MovePlanned & event)
{
    BattleView & view = *game.session.battleView;
    view.pre_pan_frame = game.session.unitViews.at(event.unitIndex).poseFrame;
    view.pre_pan_left = game.session.left;
    view.pre_pan_top = game.session.top;
}

// The pan repaints the old channels before the pose changes and the marker departs.
void mark(Game & game, const battle_event::FirstStepTaken & event)
{
    Session & session = game.session;
    BattleView & view = *session.battleView;
    const int left = std::exchange(view.pre_pan_left, session.left);
    const int top = std::exchange(view.pre_pan_top, session.top);
    const bool panned = (left != session.left) || (top != session.top);
    const Unit & unit = session.units.at(event.unitIndex);

    if (panned && event.leading)
    {
        session.battle->rotationPending = true;
    }

    session.viewOf(unit).posePending = !panned && ((unit.flags & unit_flag::aircraft) == 0U);
}

void mark(const Game & game, const battle_event::RangeRefreshed & event)
{
    redrawMap(game.session, event.changed);
}

void mark(Game & game, const battle_event::MoveOrdered & event)
{
    BattleView & view = *game.session.battleView;
    battle_view::clearSelectionMarker(&game);
    view.passengerPanelUnit = 0;
    view.panel_direction = event.direction;
    view.marker_dx = view.marker_dy = view.marker_dz = 0;
}

void mark(Game & game, const battle_event::MoveUndone & event)
{
    Session & session = game.session;
    const Unit & unit = session.units.at(event.unitIndex);
    UnitView & unitView = session.viewOf(unit);

    if ((event.unitIndex == session.selected) && unit.arrived && (session.battle->markerTime >= marker_state::markerDurationMs))
    {
        /* The follow marker is attached relative to the leader's
           rounded pixel anchor, not relative to the cell. */
        const Pixel offset = memberOffset(unit, unitView, 4);
        const Member & leader = unit.members.at(4);
        const int stagger = (binary::parity(event.from.x) == 0) ? board::elevationStep : 0;
        session.battleView->marker_dx += offset.x - (leader.x - (event.from.x * board::tilePixels));
        session.battleView->marker_dy += offset.y - (leader.y - (event.from.y * board::tilePixels) - stagger);
    }

    unitView.posePending = true;
}

// The leader keeps its next frame of the previous animation while the others start over.
void restartPoses(Game & game, const Unit & unit, int previousLength)
{
    UnitView & unitView = game.session.viewOf(unit);
    const int next = unitView.poseFrame.at(board::leader) + 1;
    unitView.poseFrame.fill(0);
    unitView.poseDelay.fill(0);
    unitView.poseFrame.at(board::leader) = next % previousLength;
    unitView.posePending = true;
}

void mark(Game & game, const battle_event::DigInStarted & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    restartPoses(game, unit, unit.timing->idleCount.at(board::heading(unit.position.facing)));
}

void mark(Game & game, const battle_event::CoverLeft & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    const int heading = board::heading(unit.position.facing);
    UnitView & unitView = game.session.viewOf(unit);
    unitView.childDugIn = false;
    restartPoses(game, unit, unit.timing->dugIn.at(heading).count);

    // As in the original, the leader can run past its idle animation into that of the next heading.
    int & frame = unitView.poseFrame.at(board::leader);

    if (unit.timing->idle.at(unit.timing->idleStart.at(heading) + frame).ms == 0)
    {
        frame = 0;
    }

    game.session.battleView->await_hover = true;
}

void mark(const Game & game, const battle_event::AltitudeChanged & event)
{
    constexpr int holdMs = 300;
    BattleView & view = *game.session.battleView;
    const Unit & unit = game.session.units.at(event.unitIndex);
    view.panel_direction = board::heading(unit.position.facing);

    if (unit.route.active)
    {
        return;
    }

    /* The marker stays at its original center until attachment records the offset from the
       aircraft's new anchor. */
    if (game.session.battle->markerTime < holdMs)
    {
        view.marker_dy += event.change - (event.change > 0 ? 1 : -1);
    }

    view.marker_dz += event.change;
}

void mark(const Game & game, const battle_event::SquadRotated & event)
{
    if (game.session.battle->markerTime >= marker_state::markerDurationMs)
    {
        game.session.battleView->marker_dx += event.dx;
        game.session.battleView->marker_dy += event.dy;
    }
}

void mark(const Game & game, const battle_event::StepFinished & event)
{
    const Map & map = game.session.map;
    const Unit & unit = game.session.units.at(event.unitIndex);
    const Position next = unit.route.next;
    game.session.battleView->marker_dx = (unit.position.x - next.x) * board::tilePixels;
    game.session.battleView->marker_dy = groundY(map, unit.position) - groundY(map, next);
}

void mark(const Game & game, const battle_event::RotatedInPlace & /*event*/)
{
    game.session.battleView->projected_spans = false;
}

void mark(const Game & game, const battle_event::AttackStarted & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);

    if (!unit.route.rotating)
    {
        game.session.battleView->panel_direction = board::heading(unitFrame(unit));
    }
}

void mark(const Game & game, const battle_event::AttackPending & /*event*/)
{
    game.session.battleView->combat_hover = true;
}

void mark(const Game & game, const battle_event::TargetMissing & /*event*/)
{
    game.session.battleView->await_hover = true;
}

void mark(const Game & game, const battle_event::PanelChanged & /*event*/)
{
    game.session.battleView->repaint = true;
}

void mark(const Game & game, const battle_event::OrdersChanged & /*event*/)
{
    game.session.battleView->refresh_hint = true;
}

void mark(const Game & game, const battle_event::ObjectiveTaken & event)
{
    game.session.battleView->objective_frame.at(event.objective) = 0;
    game.session.battleView->objective_delay.at(event.objective) = 0;
}

void mark(const Game & game, const battle_event::ScoresSettled & /*event*/)
{
    std::ranges::transform(game.session.armies, game.session.battleView->displayed_score.begin(), &Army::points);
}

void mark(Game & game, const battle_event::TargetFound & event)
{
    flashTarget(&game.session, &game.session.units.at(event.unitIndex));
}

void mark(Game & game, const battle_event::SelectionLeft & /*event*/)
{
    battle_view::clearSelectionMarker(&game);
}

void showSelection(Game & game, int unitIndex)
{
    BattleView & view = *game.session.battleView;
    const Unit & unit = game.session.units.at(unitIndex);
    view.await_hover = true;
    view.marker_dx = view.marker_dy = view.marker_dz = 0;
    battle_sound::selectForBattle(game, unit);
    battle_view::follow(&game, &unit, battle_view::Framing::IncludeTarget);
}

void mark(Game & game, const battle_event::UnitSelected & event)
{
    showSelection(game, event.unitIndex);
}

void mark(Game & game, const battle_event::StrikeEnded & event)
{
    BattleView & view = *game.session.battleView;
    view.repaint = true;
    view.picked = false;

    if (!game.session.units.at(event.unitIndex).detached)
    {
        game.session.battle->markerTime = marker_state::markerDue;
        showSelection(game, event.unitIndex);
        refreshSelection(&game.session);
    }
}

void mark(const Game & game, const battle_event::MoveInterrupted & event)
{
    BattleView & view = *game.session.battleView;
    view.refresh_hint = true;
    view.await_hover |= event.walking;
}

// The panel keeps showing the unit during the other turns.
void mark(Game & game, const battle_event::TurnEnding & /*event*/)
{
    Battle & battle = *game.session.battle;
    const Unit & unit = game.session.units.at(game.session.selected);
    const bool turning = unit.route.rotating && (unit.route.count != 0) && !unit.route.active && unit.undo.valid;
    battle.localDirection = turning ? game.session.battleView->panel_direction : board::heading(unit.position.facing);
    battle.localUndo = unit.undo.valid;

    if (battle.markerTime >= 0)
    {
        battle_view::clearSelectionMarker(&game);
    }
}

void mark(Game & game, const battle_event::AiDecides & /*event*/)
{
    game.session.pointer = 0;
}

void mark(Game & game, const battle_event::RoundStarted & event)
{
    constexpr int blockedPointer = 8;
    BattleView & view = *game.session.battleView;

    if (event.blocked)
    {
        game.session.pointer = blockedPointer;
    }

    view.hide_hint = true;
    view.key_hover = 0;
}

} // namespace

void showRange(Session & session)
{
    if (updateRange(session))
    {
        BattleView & view = *session.battleView;
        view.terrain_dirty = view.repaint = true;
    }
}

void refreshSelection(Session * session)
{
    redrawMap(*session, updateRange(*session));
}

void battle_markers::listen(Game & game)
{
    game.events.add([&game](const Event & event)
                    { std::visit([&game](const auto & occurred) { mark(game, occurred); }, event); });
}
