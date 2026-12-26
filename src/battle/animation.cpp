#include "battle/animation.hpp"
#include "battle/firing.hpp"
#include "battle/loop.hpp"
#include "battle/sound.hpp"
#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/ui/battle_view.hpp"
#include "fl/ui/unit_view.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <utility>

namespace
{

void tickMember(const Unit * unit, UnitView & unitView, int i, int dir, bool covered, int elapsed)
{
    const UnitArt * art = memberArt(unit->art, i);
    int length = art->frames.at(dir);

    if (unit->digging)
    {
        length = art->dig_frames;
    }
    else if (covered)
    {
        length = art->cover_frames.at(dir);
    }

    const auto duration = [art, dir, covered, digging = unit->digging](int index)
    {
        if (digging)
        {
            return art->dig.at(index).duration;
        }

        if (covered)
        {
            return art->cover.at(dir).at(index).duration;
        }

        return art->idle.at(art->start.at(dir) + index).duration;
    };
    int frame = unitView.pose_frame.at(i);
    int delay = unitView.pose_delay.at(i);

    if ((covered || unit->digging) && (frame >= length))
    {
        frame = 0;
    }

    /* Each child finishes its own recoil and retries the idle pose
       with zero elapsed time, independently of the leader. */
    if (delay < 0)
    {
        // The recoil callback reinstalls idle as a new action, starting at step zero.
        frame = 0;
        unitView.next_pose.at(i) = false;
        unitView.pose_delay.at(i) += elapsed;

        if (unitView.pose_delay.at(i) < 0)
        {
            return;
        }

        delay = 0;
    }

    if (delay == 0)
    {
        if (!unit->digging && unitView.next_pose.at(i) && (length > 1))
        {
            frame = 1;
        }

        delay = duration(frame) + unit->memberDelays.at(i);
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

        delay += duration(frame) + unit->memberDelays.at(i);
    }

    unitView.pose_frame.at(i) = frame;
    unitView.pose_delay.at(i) = delay;
}

void tickPose(Unit * unit, UnitView & unitView, int elapsed)
{
    constexpr unsigned recoilLock = 0x100U;
    constexpr unsigned skipIdle = unit_flag::destroyed | unit_flag::inTransit;

    // The first tick only installs the recoil frame.
    if (unit->recoil_pending)
    {
        elapsed = 0;
    }

    unit->recoil_pending = false;

    if (unit->recoil != 0)
    {
        unit->recoil_time -= elapsed;
    }

    if ((unit->recoil != 0) && (unit->recoil_time <= 0))
    {
        combat::finishLaunch(*unit);
        unit->recoil = unit->recoil_time = 0;
    }

    /* A second shot can pan the camera before its first animation tick.
       Until then the previously installed channels still supply the image. */
    unitView.displayed_recoil = unit->recoil;
    unitView.displayed_time = unit->recoil_time;
    unitView.displayed_scatter = unitView.scatter;
    unitView.pose_pending = false;

    if (((unit->flags & skipIdle) != 0U) || unit->route.active || (binary::masked(unit->recoil, recoilLock) != 0))
    {
        return;
    }

    const int dir = board::heading(unit->position.facing);
    const bool infantry = (unit->flags & unit_flag::squad) != 0U;

    /* A multi-channel vehicle's passengers resume their idle sequence
       after recoil too. Vehicles have no per-child delay rolls. */
    if (!infantry && ((unit->flags & unit_flag::titan) == 0U) && (unitView.pose_delay.at(4) == 0) &&
        (unit->art->frames.at(dir) <= 1))
    {
        return;
    }

    for (int i = infantry ? 0 : 4; i < board::squadMembers; i++)
    {
        if ((infantry && !unit->isAlive(i)) || (unit->arrived && unit->members.at(i).walking))
        {
            continue;
        }

        const bool covered = infantry && (i == 4 ? unit->covered : unitView.child_cover);
        tickMember(unit, unitView, i, dir, covered, elapsed);
    }
}

void tickMarkers(Game * game, int delta)
{
    const Session * s = &game->session;
    Battle * battle = s->battle.get();
    BattleView & view = *s->battleView;

    if (game->session.painted && (delta > 0) && (battle->marker_time != marker_state::markerAbsent) &&
        (battle->marker_time < marker_state::markerDurationMs))
    {
        battle->marker_time += delta;
        /* Keep the entering marker during pursuit. On completion it attaches at the unit's current
           pixel position, before this tick's drive step. */
        const Unit * left = &s->units.at(s->selected);

        if ((battle->marker_time >= marker_state::markerDurationMs) && (s->turn == s->owner) && left->route.charging &&
            left->route.active && !left->route.turning && ((left->flags & (unit_flag::aircraft | unit_flag::squad)) == 0U))
        {
            view.marker_dx = (view.charge_origin.x * board::tilePixels) - left->members.at(4).x;
            view.marker_dy = groundY(&s->map, view.charge_origin) - left->members.at(4).y;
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
    if (battle.fields)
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

    for (unsigned i = 0; i < battleRegion(&game->session)->objective_count; i++)
    {
        const int action = game->session.objective_owner.at(i) + 1;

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
    const auto & poses = unit.art->drive.front().at(board::heading(unit.recall_frame));
    flight.delay -= elapsed;

    while ((flight.remaining > 0) && (flight.delay <= 0))
    {
        if (std::cmp_greater_equal(flight.frame, poses.size()) || (poses.at(flight.frame).count == 0))
        {
            flight.frame = 0;
        }

        const Pose & pose = poses.at(flight.frame++);
        constexpr int speed = 4;
        flight.x += board::heading(unit.recall_frame) == board::west ? -speed : speed;
        flight.delay += pose.duration;
        flight.remaining -= speed;
    }
}

void tickUnits(Game * game, int delta)
{
    const Battle * battle = game->session.battle.get();
    BattleView & view = *game->session.battleView;

    if (view.zoom_changed)
    {
        view.projected_spans = game->session.zoom == 4;
        view.key_hover = 0;
        view.zoom_changed = false;
    }

    game->session.painted = true;
    view.repaint = true;

    if (((battle->pending == field_action::moving) || (battle->pending == field_action::withdraw) || battle->finishing_step) &&
        (delta > 0))
    {
        advanceRoutes(game, delta);
    }

    for (int i = 0; i < game->session.count; i++)
    {
        Unit * unit = &game->session.units.at(i);
        UnitView & unitView = game->session.viewOf(*unit);

        if (unitView.returning.remaining > 0)
        {
            tickReturnFlight(*unit, unitView, delta);
        }

        if (unit->transfer_action != 0)
        {
            transferTick(game, unit, delta);

            if (unit->transfer_action != 0)
            {
                continue;
            }
        }

        if (!game->picker.owners)
        {
            tickPose(unit, unitView, delta);
        }
        else
        {
            const auto previous = unitView.pose_frame;
            tickPose(unit, unitView, delta);

            if (previous != unitView.pose_frame)
            {
                game->picker.changed.at(i) = true;
            }
        }
    }
}

} // namespace

void tickAnimation(Game * game, uint32_t now, int32_t elapsed)
{
    Battle * battle = game->session.battle.get();
    BattleView & view = *game->session.battleView;
    const int delta = static_cast<int>((battle->speed + 1U) * static_cast<uint32_t>(elapsed)) / 2;

    const bool waiting = battle->delay > 0;

    if (waiting)
    {
        battle->delay -= delta;
    }

    if (waiting && (battle->delay <= 0))
    {
        expireDelay(game);

        // The last unit to act may be gone during the review, which closes the battle.
        if (!game->session.battle)
        {
            return;
        }
    }

    // The engine gains one step per animation tick, even between orders.
    if ((battle->pending != 0) && !battle->no_selection && (game->session.selected >= 0) &&
        (game->session.selected < game->session.count))
    {
        battle_sound::raiseMotion(*game, game->session.units.at(game->session.selected));
    }

    if (game->observeTick != nullptr)
    {
        game->observeTick(now - game->initial_counter, delta);
    }

    battle->turn_pending = false;
    view.terrain_dirty |= std::exchange(view.redraw_due, false);

    if ((battle->pose_time.front() != 0) || (battle->pose_time.at(1) != 0))
    {
        advanceCloseCombat(game, delta);
    }

    if ((battle->pulse_count != 0) || (battle->push_count != 0) || (battle->shot_count != 0) || (battle->blast_count != 0) ||
        (battle->trail_count != 0) || (battle->smoke_count != 0) || (battle->cloud_count != 0) ||
        (battle->secondary_count != 0) || (battle->burning != 0) || !battle->leaks.empty() || !battle->shields.empty() ||
        (battle->recorded_count < battle->fallen_count))
    {
        advanceProjectiles(game, delta);

        if ((battle->shot_count == 0) && (battle->blast_count == 0) && (battle->pending == field_action::waitUnit))
        {
            battle->pending = field_action::pause;
            constexpr int pauseMs = 750;
            battle->delay = pauseMs;
        }
    }

    tickMarkers(game, delta);
    tickTarget(*game->session.battleView, delta);
    tickAreas(*game->session.battle, *game->session.battleView, delta);
    tickObjectives(game, delta);
    tickUnits(game, delta);
}

void tickDeployment(Session & session, int elapsed)
{
    constexpr int maxStepMs = 1000;
    const int delta = std::clamp(elapsed, 0, maxStepMs);
    session.painted = true;

    for (auto & unit : std::span{session.units}.first(session.count))
    {
        if ((unit.side != session.owner) || (unit.sheet == nullptr))
        {
            continue;
        }

        UnitView & unitView = session.viewOf(unit);
        const int direction = board::heading(unit.position.facing);
        const int members = squadSize(unit.unitType);

        for (int j = 0; j < members; j++)
        {
            const int member = (j + 4) % board::squadMembers;
            const auto & sequence = unit.sheet->sequence(member, direction, unit.covered);
            auto & frame = unitView.pose_frame.at(member);
            auto & delay = unitView.pose_delay.at(member);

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
