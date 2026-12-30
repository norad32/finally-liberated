#include "battle/session/animation.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle_view/announcements.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/battle_view/unit_view.hpp"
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

void tickSquadMember(const Unit & unit, UnitView & unitView, int i, int facing, bool entrenched, int elapsed)
{
    const UnitTiming & timing = squadMemberTiming(unit.timing, i);
    int length = timing.idleCount.at(facing);

    if (unit.entrenching)
    {
        length = timing.entrenchAnimation.count;
    }
    else if (entrenched)
    {
        length = timing.entrenched.at(facing).count;
    }

    const auto duration = [&timing, facing, entrenched, entrenching = unit.entrenching](int index)
    {
        if (entrenching)
        {
            return timing.entrenchAnimation.ms.at(index);
        }

        if (entrenched)
        {
            return timing.entrenched.at(facing).ms.at(index);
        }

        return timing.idle.at(timing.idleStart.at(facing) + index).ms;
    };
    int frame = unitView.poseFrame.at(i);
    int delay = unitView.poseDelay.at(i);

    if ((entrenched || unit.entrenching) && (frame >= length))
    {
        frame = 0;
    }

    /* Each squad member finishes its own recoil and retries the idle pose
       with zero elapsed time, independently of the squad leader. */
    if (delay < 0)
    {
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
        if (!unit.entrenching && unitView.nextPose.at(i) && (length > 1))
        {
            frame = 1;
        }

        delay = duration(frame) + unit.squadMemberDelays.at(i);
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

        delay += duration(frame) + unit.squadMemberDelays.at(i);
    }

    unitView.poseFrame.at(i) = frame;
    unitView.poseDelay.at(i) = delay;
}

void tickPose(const Unit & unit, UnitView & unitView, int elapsed)
{
    constexpr unsigned recoilLock = 0x100U;
    constexpr unsigned skipIdle = unit_flag::destroyed | unit_flag::inTransit;

    /* A second shot can pan the camera before its first animation tick.
       Until then the previously installed layers still supply the image. */
    unitView.displayedRecoil = unit.recoil;
    unitView.displayedTime = unit.recoilTime;
    unitView.displayedMemberOffsets = unit.memberOffsets;
    unitView.posePending = false;

    if (((unit.flags & skipIdle) != 0U) || unit.route.active || (binary::masked(unit.recoil, recoilLock) != 0))
    {
        return;
    }

    const int facing = board::facing(unit.position.facing);
    const bool infantry = (unit.flags & unit_flag::squad) != 0U;

    /* A multi-layer vehicle's passengers resume their idle sequence
       after recoil too. Vehicles have no per-member delay rolls. */
    if (!infantry && ((unit.flags & unit_flag::titan) == 0U) && (unitView.poseDelay.at(4) == 0) &&
        (unit.timing->idleCount.at(facing) <= 1))
    {
        return;
    }

    for (int i = infantry ? 0 : 4; i < board::squadMembers; i++)
    {
        if ((infantry && !unit.isAlive(i)) || (unit.arrived && unit.squadMembers.at(i).walking))
        {
            continue;
        }

        const bool entrenched = infantry && (i == 4 ? unit.entrenched : unit.squadMembersEntrenched);
        tickSquadMember(unit, unitView, i, facing, entrenched, elapsed);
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

        if ((battle->markerTime >= marker_state::markerDurationMs) && (s->currentPlayer == s->viewer) && unit.route.charging &&
            unit.route.active && !unit.route.rotating && ((unit.flags & (unit_flag::flyer | unit_flag::squad)) == 0U))
        {
            view.marker_dx = (view.charge_origin.x * board::tilePixels) - unit.squadMembers.at(4).x;
            view.marker_dy = groundY(s->map, view.charge_origin) - unit.squadMembers.at(4).y;
        }
    }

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
    if (battle.deflectorShields)
    {
        if (view.deflectorShieldDelay == 0)
        {
            view.deflectorShieldDelay = view.deflectorShield.front().duration;
        }
        else
        {
            view.deflectorShieldDelay -= delta;
        }

        while (view.deflectorShieldDelay <= 0)
        {
            view.deflectorShieldFrame = 1 - view.deflectorShieldFrame;
            view.deflectorShieldDelay += view.deflectorShield.at(view.deflectorShieldFrame).duration;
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
    const auto & steps = unit.timing->drive.front().at(board::facing(unit.recallFrame));
    flight.delay -= elapsed;

    while ((flight.remaining > 0) && (flight.delay <= 0))
    {
        if (flight.frame >= steps.count)
        {
            flight.frame = 0;
        }

        constexpr int speed = 4;
        flight.x += board::facing(unit.recallFrame) == board::west ? -speed : speed;
        flight.delay += steps.steps.at(flight.frame++).ms;
        flight.remaining -= speed;
    }
}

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
        if (!battle.activity.idle() && !battle.noSelection && (session.selected >= 0) && (session.selected < session.count))
        {
            battle_sound::raiseMotion(*game_, session.units.at(session.selected));
        }

        if (game_->observeTick != nullptr)
        {
            game_->observeTick(now_ - game_->initial_counter, ms);
        }

        view.animationTime += static_cast<uint32_t>(ms);
        view.terrain_dirty |= std::exchange(view.redraw_due, false);
    }

    void beforeMovingBarrages(int ms) override { battle_effects::beforeMovingBarrages(*game_, ms); }
    void afterMovingBarrages(int ms) override { battle_effects::afterMovingBarrages(*game_, ms); }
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
        if ((unit.armyIndex != session.viewer) || (unit.sheet == nullptr))
        {
            continue;
        }

        UnitView & unitView = session.viewOf(unit);
        const int facing = board::facing(unit.position.facing);
        const int squadMembers = squadSize(*unit.unitType);

        for (int j = 0; j < squadMembers; j++)
        {
            const int squadMember = (j + 4) % board::squadMembers;
            const auto & sequence = unit.sheet->sequence(squadMember, facing, unit.entrenched);
            auto & frame = unitView.poseFrame.at(squadMember);
            auto & delay = unitView.poseDelay.at(squadMember);

            if (delay == 0)
            {
                delay = sequence.front().duration + unit.squadMemberDelays.at(squadMember);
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

                delay += sequence.at(frame).duration + unit.squadMemberDelays.at(squadMember);
            }
        }
    }
}
