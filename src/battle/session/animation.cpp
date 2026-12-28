#include "battle/session/animation.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/battle_view/announcements.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/ui/battle_view.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <utility>

namespace
{

void tickMember(const Unit & unit, UnitView & unitView, int i, int dir, bool dugIn, int elapsed)
{
    const UnitTiming & timing = memberTiming(unit.timing, i);
    int length = timing.idleCount.at(dir);

    if (unit.digging)
    {
        length = timing.dig.count;
    }
    else if (dugIn)
    {
        length = timing.dugIn.at(dir).count;
    }

    const auto duration = [&timing, dir, dugIn, digging = unit.digging](int index)
    {
        if (digging)
        {
            return timing.dig.ms.at(index);
        }

        if (dugIn)
        {
            return timing.dugIn.at(dir).ms.at(index);
        }

        return timing.idle.at(timing.idleStart.at(dir) + index).ms;
    };
    int frame = unitView.poseFrame.at(i);
    int delay = unitView.poseDelay.at(i);

    if ((dugIn || unit.digging) && (frame >= length))
    {
        frame = 0;
    }

    /* Each child finishes its own recoil and retries the idle pose
       with zero elapsed time, independently of the leader. */
    if (delay < 0)
    {
        // The recoil callback reinstalls idle as a new action, starting at step zero.
        frame = 0;
        unitView.nextPose.at(i) = false;
        unitView.poseDelay.at(i) += elapsed;

        if (unitView.poseDelay.at(i) < 0)
        {
            return;
        }

        delay = 0;
    }

    if (delay == 0)
    {
        if (!unit.digging && unitView.nextPose.at(i) && (length > 1))
        {
            frame = 1;
        }

        delay = duration(frame) + unit.memberDelays.at(i);
    }
    else
    {
        delay -= elapsed;
    }

    while (delay <= 0)
    {
        if (++frame >= length)
        {
            frame = 0;
        }

        delay += duration(frame) + unit.memberDelays.at(i);
    }

    unitView.poseFrame.at(i) = frame;
    unitView.poseDelay.at(i) = delay;
}

void tickPose(const Unit & unit, UnitView & unitView, int elapsed)
{
    constexpr unsigned recoilLock = 0x100U;
    constexpr unsigned skipIdle = unit_flag::destroyed | unit_flag::inTransit;

    /* A second shot can pan the camera before its first animation tick.
       Until then the previously installed channels still supply the image. */
    unitView.displayedRecoil = unit.recoil;
    unitView.displayedTime = unit.recoilTime;
    unitView.displayedScatter = unit.scatter;
    unitView.posePending = false;

    if (((unit.flags & skipIdle) != 0U) || unit.route.active || (binary::masked(unit.recoil, recoilLock) != 0))
    {
        return;
    }

    const int dir = board::heading(unit.position.facing);
    const bool infantry = (unit.flags & unit_flag::squad) != 0U;

    /* A multi-channel vehicle's passengers resume their idle sequence
       after recoil too. Vehicles have no per-child delay rolls. */
    if (!infantry && ((unit.flags & unit_flag::titan) == 0U) && (unitView.poseDelay.at(4) == 0) &&
        (unit.timing->idleCount.at(dir) <= 1))
    {
        return;
    }

    for (int i = infantry ? 0 : 4; i < board::squadMembers; i++)
    {
        if ((infantry && !unit.isAlive(i)) || (unit.arrived && unit.members.at(i).walking))
        {
            continue;
        }

        const bool dugIn = infantry && (i == 4 ? unit.dugIn : unitView.childDugIn);
        tickMember(unit, unitView, i, dir, dugIn, elapsed);
    }
}

void tickMarkers(Game * game, int delta)
{
    const Session * s = &game->session;
    Battle * battle = s->battle.get();
    BattleView & view = *s->battleView;

    if (game->session.painted && (delta > 0) && (battle->markerTime != marker_state::markerAbsent) &&
        (battle->markerTime < marker_state::markerDurationMs))
    {
        battle->markerTime += delta;
        /* Keep the entering marker during pursuit. On completion it attaches at the unit's current
           pixel position, before this tick's drive step. */
        const Unit & unit = s->units.at(s->selected);

        if ((battle->markerTime >= marker_state::markerDurationMs) && (s->turn == s->viewer) && unit.route.charging &&
            unit.route.active && !unit.route.rotating && ((unit.flags & (unit_flag::aircraft | unit_flag::squad)) == 0U))
        {
            view.marker_dx = (view.charge_origin.x * board::tilePixels) - unit.members.at(4).x;
            view.marker_dy = groundY(s->map, view.charge_origin) - unit.members.at(4).y;
        }
    }

    /* Exit SETs advance on scaled animation ticks too. The
       first tick installs their first frame at age zero. */
    for (int i = 0; i < game->session.departures_count; i++)
    {
        int * age = &game->session.departures.at(i).age;

        if (*age < 0)
        {
            *age = 0;
        }
        else if (*age < marker_state::markerDurationMs)
        {
            *age += delta;
        }
    }
}

void tickTarget(BattleView & view, int delta)
{
    if (view.target_cycles != 0)
    {
        if (view.target_delay != 0)
        {
            view.target_delay -= delta;
        }
        else
        {
            view.target_delay = view.target_marker.front().duration;
        }

        while (view.target_delay <= 0)
        {
            view.target_frame++;

            if (std::cmp_equal(view.target_frame, game_limits::effectFrames))
            {
                view.target_frame = 0;

                if ((--view.target_cycles) == 0)
                {
                    break;
                }
            }

            view.target_delay += view.target_marker.at(view.target_frame).duration;
        }
    }
}

void tickAreas(const Battle & battle, BattleView & view, int delta)
{
    if (battle.forceFields)
    {
        if (view.field_delay == 0)
        {
            view.field_delay = view.field.front().duration;
        }
        else
        {
            view.field_delay -= delta;
        }

        while (view.field_delay <= 0)
        {
            view.field_frame = 1 - view.field_frame;
            view.field_delay += view.field.at(view.field_frame).duration;
        }
    }

    for (auto & a : view.areas)
    {
        if (a.delay == 0)
        {
            a.delay = a.poses.front().duration;
        }
        else
        {
            a.delay -= delta;
        }

        while (a.delay <= 0)
        {
            a.frame = (a.frame + 1) % a.count;
            a.delay += a.poses.at(a.frame).duration;
        }
    }
}

void tickObjectives(Game * game, int delta)
{
    BattleView & view = *game->session.battleView;
    constexpr int unownedFrames = static_cast<int>(game_limits::objectiveFrames);

    for (unsigned i = 0; i < battleRegion(game->session)->objectiveCount; i++)
    {
        const int action = game->session.objectiveOwner.at(i) + 1;

        if (view.objective_delay.at(i) == 0)
        {
            view.objective_delay.at(i) = view.objective.at(action).front().duration;
        }
        else
        {
            view.objective_delay.at(i) -= delta;
        }

        while (view.objective_delay.at(i) <= 0)
        {
            view.objective_frame.at(i) = (view.objective_frame.at(i) + 1) % ((action != 0) ? unownedFrames / 2 : unownedFrames);
            view.objective_delay.at(i) += view.objective.at(action).at(view.objective_frame.at(i)).duration;
        }
    }
}

void tickReturnFlight(const Unit & unit, UnitView & unitView, int elapsed)
{
    auto & flight = unitView.returning;
    const auto & steps = unit.timing->drive.front().at(board::heading(unit.recallFrame));
    flight.delay -= elapsed;

    while ((flight.remaining > 0) && (flight.delay <= 0))
    {
        if (flight.frame >= steps.count)
        {
            flight.frame = 0;
        }

        constexpr int speed = 4;
        flight.x += board::heading(unit.recallFrame) == board::west ? -speed : speed;
        flight.delay += steps.steps.at(flight.frame++).ms;
        flight.remaining -= speed;
    }
}

// Shows each unit after its rules have moved on.
void tickUnits(Game * game, int delta)
{
    for (int i = 0; i < game->session.count; i++)
    {
        const Unit & unit = game->session.units.at(i);
        UnitView & unitView = game->session.viewOf(unit);

        if (unitView.returning.remaining > 0)
        {
            tickReturnFlight(unit, unitView, delta);
        }

        if (unit.transferAction != 0)
        {
            continue;
        }

        const auto previous = unitView.poseFrame;
        tickPose(unit, unitView, unit.recoilBegan ? 0 : delta);

        if (game->picker.owners && (previous != unitView.poseFrame))
        {
            game->picker.changed.at(i) = true;
        }
    }
}

class GameView : public StepView
{
    Game * game_;
    uint32_t now_;

public:
    GameView(Game & game, uint32_t now) : game_{&game}, now_{now} {}

    void begin(int ms) override
    {
        const Session & session = game_->session;
        const Battle & battle = *session.battle;
        BattleView & view = *session.battleView;

        // The engine gains one step per animation tick, even between orders.
        if (!battle.phase.idle() && !battle.noSelection && (session.selected >= 0) && (session.selected < session.count))
        {
            battle_sound::raiseMotion(*game_, session.units.at(session.selected));
        }

        if (game_->observeTick != nullptr)
        {
            game_->observeTick(now_ - game_->initial_counter, ms);
        }

        view.terrain_dirty |= std::exchange(view.redraw_due, false);
    }

    void beforePulses(int ms) override { battle_effects::beforePulses(*game_, ms); }
    void afterPulses(int ms) override { battle_effects::afterPulses(*game_, ms); }
    void afterShots() override { battle_effects::afterShots(*game_); }

    void beforeUnits(int ms) override
    {
        Session & session = game_->session;
        BattleView & view = *session.battleView;
        tickMarkers(game_, ms);
        tickTarget(view, ms);
        tickAreas(*session.battle, view, ms);
        tickObjectives(game_, ms);

        if (view.zoom_changed)
        {
            view.projected_spans = session.zoom == 4;
            view.key_hover = 0;
            view.zoom_changed = false;
        }

        session.painted = true;
        view.repaint = true;
    }

    void afterUnits(int ms) override
    {
        tickUnits(game_, ms);
        battle_announcements::writeDueAutosave(*game_);
    }
};

} // namespace

void tickAnimation(Game * game, uint32_t now, int32_t elapsed)
{
    GameView view{*game, now};
    const Battle & battle = *game->session.battle;
    stepBattle(*game, static_cast<int>((battle.speed + 1U) * static_cast<uint32_t>(elapsed)) / 2, view);
}

void tickDeployment(Session & session, int elapsed)
{
    constexpr int maxStepMs = 1000;
    const int delta = std::clamp(elapsed, 0, maxStepMs);
    session.painted = true;

    for (auto & unit : std::span{session.units}.first(session.count))
    {
        if ((unit.side != session.viewer) || (unit.sheet == nullptr))
        {
            continue;
        }

        UnitView & unitView = session.viewOf(unit);
        const int direction = board::heading(unit.position.facing);
        const int members = squadSize(*unit.unitType);

        for (int j = 0; j < members; j++)
        {
            const int member = (j + 4) % board::squadMembers;
            const auto & sequence = unit.sheet->sequence(member, direction, unit.dugIn);
            auto & frame = unitView.poseFrame.at(member);
            auto & delay = unitView.poseDelay.at(member);

            if (delay == 0)
            {
                delay = sequence.front().duration + unit.memberDelays.at(member);
                continue;
            }

            delay -= delta;

            while (delay <= 0)
            {
                frame++;

                if (std::cmp_equal(frame, sequence.size()) || (sequence.at(frame).count == 0))
                {
                    frame = 0;
                }

                delay += sequence.at(frame).duration + unit.memberDelays.at(member);
            }
        }
    }
}
