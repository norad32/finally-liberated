#include "battle/movement/motion.hpp"
#include "fl/battle.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace motion_rules
{

constexpr int restingSquad = 0x1600;
constexpr int climbing = 0x800;
constexpr int descending = 0x1000;

} // namespace motion_rules

namespace
{

/* Choose a straight run, rounding each component independently. Diagonals count twice in
   the error comparison, not in the travel. */
int approach(int dx, int dy, int pose, int * x, int * y)
{
    static constexpr std::array<int, record_size::directions> vx = {{0, 2, 4, 2, 0, -2, -4, -2}};
    static constexpr std::array<int, record_size::directions> vy = {{-2, -1, 0, 1, 2, 1, 0, -1}};
    constexpr unsigned uphill = 0x2000U;
    constexpr unsigned downhill = 0x4000U;
    const int slope = binary::masked(pose, uphill) != 0 ? -1 : static_cast<int>(binary::masked(pose, downhill) != 0);
    int best = -1;
    int error = (dx * dx) + (dy * dy);

    for (int d = 0; d < board::directions; d++)
    {
        const int scale = 1 + binary::parity(d);
        const int a = (scale * vx.at(d)) - dx;
        const int b = (scale * (vy.at(d) + slope)) - dy;

        if ((a * a) + (b * b) < error)
        {
            best = d;
            error = (a * a) + (b * b);
        }
    }

    if (best < 0)
    {
        return -1;
    }

    const int sx = vx.at(best);
    const int sy = vy.at(best) + slope;
    int count = (sx != 0) ? (binary::floorShift(sx, 1) + dx) / sx : 1;

    if (sy != 0)
    {
        const int n = (binary::floorShift(sy, 1) + dy) / sy;

        count = std::min(n, count);
    }

    if (count <= 0)
    {
        return -1;
    }

    *x = sx * count;
    *y = sy * count;
    return best;
}

void nextRun(Member * member, int facing, int pose, bool firstLeader)
{
    int x{};
    int y{};
    const int d = approach(member->goal_x - member->x, member->goal_y - member->y, pose, &x, &y);
    member->walking = d >= 0;
    const int action = member->walking ? board::withHeading(pose, d) : facing;

    if (action != member->action)
    {
        member->frame = 0;
    }

    member->action = action;
    member->delay = member->wait = 0;

    if (!member->walking)
    {
        member->goal_x = member->x;
        member->goal_y = member->y;
        return;
    }

    member->end_x = member->x + x;
    member->end_y = member->y + y;

    if (!firstLeader && (approach(member->goal_x - member->end_x, member->goal_y - member->end_y, pose, &x, &y) < 0))
    {
        member->goal_x = member->end_x;
        member->goal_y = member->end_y;
    }
}

void captureSquadPositions(const MatchState & session, Unit & unit)
{
    const int x = unit.position.x * board::tilePixels;
    const int y = groundY(&session.map, unit.position);

    for (int i = 0; i < board::squadMembers; i++)
    {
        int offsetX{};
        int offsetY{};
        memberOffset(unit, session.viewOf(unit), i, &offsetX, &offsetY);
        unit.members.at(i) = Member{.x = x + offsetX, .y = y + offsetY};
    }
}

} // namespace

void map_input::turnSelected(MatchState & session, int direction)
{
    Unit & unit = session.units.at(session.selected);

    if (unit.isSquad() && !unit.arrived && !unit.dugIn)
    {
        captureSquadPositions(session, unit);
    }

    // The compass and requested facing change immediately, the pose on the next route poll.
    const int heading = board::heading(unitFrame(&unit));
    unit.position.facing = board::withHeading(unit.position.facing, direction);
    unit.route = Route{.heading = heading, .goal = unit.position, .turning = true, .inPlace = true};
    session.battle->phase.move();
}

/* Start at the displayed positions, even if the previous step rounded
   short of a requested pixel. The second half gets a fresh scatter. */
void startWalk(MatchState * session, Unit * unit, CosmeticRandom random, bool second, int bank)
{
    unit->dugIn = false;
    const Position position = unit->position;
    const Position q = unit->route.next;
    const int d = board::heading(q.facing);

    if ((bank != 0) &&
        ((unit->timing->drive.at(bank).at(d).count == 0) || (memberTiming(unit->timing, 0).drive.at(bank).at(d).count == 0)))
    {
        bank = 0;
    }

    constexpr std::array<int, 3> walkModes{16, 0x2008, 0x4008};
    const int pose = board::withHeading(walkModes.at(bank), d);
    int x = position.x * board::tilePixels;
    int y = groundY(&session->map, position);
    bool centered = false;

    if (!second)
    {
        if (!unit->arrived)
        {
            captureSquadPositions(*session, *unit);
        }

        const Cell * left = mapCell(&session->map, position.x, position.y);
        const Cell * right = mapCell(&session->map, q.x, q.y);
        constexpr int crossingShift = 8;
        centered =
            (binary::parity(d) != 0) && (((left->crossings & binary::bit(crossingShift + (d / 2))) != 0) ||
                                         ((right->crossings & binary::bit(crossingShift + (board::opposite(d) / 2))) != 0));
        x += (q.x - position.x) * board::halfTile;
        y += ((q.y - position.y) * board::halfTile) + ((binary::parity(position.x) - binary::parity(q.x)) * board::quarterTile);

        /* Only the midpoint follows the slope. Keep the destination at the projected tile center
           even on an inclined walking bank. */
        if (bank == 1)
        {
            y -= board::quarterTile;
        }
        else if (bank == 2)
        {
            y += board::quarterTile;
        }
    }

    unit->position.facing = q.facing;
    unit->arrived = false;
    scatterSquadMembers(*session, *unit, random);

    for (int i = 0; i < board::squadMembers; i++)
    {
        if (!unit->isAlive(i))
        {
            continue;
        }

        Member * member = &unit->members.at(i);
        int dx = 0;
        int dy = 0;

        if (!centered)
        {
            memberOffset(*unit, session->viewOf(*unit), i, &dx, &dy);
        }

        member->goal_x = x + dx;
        member->goal_y = y + dy;

        if ((i == board::leader) || !member->walking)
        {
            nextRun(member, d, pose, i == board::leader);
        }

        unit->squad_x.at(i) = static_cast<int16_t>(member->goal_x);
        unit->squad_y.at(i) = static_cast<int16_t>(member->goal_y);
    }

    unit->second_half = static_cast<int16_t>(second);
    unit->squad_pose = static_cast<int16_t>(pose);
    unit->squad_flags = motion_rules::restingSquad;
}

int unitFrame(const Unit * unit)
{
    if (unit->recall_frame != 0)
    {
        return unit->recall_frame;
    }

    if (unit->transfer_action != 0)
    {
        return unit->transfer_action;
    }

    if (unit->embarked_pose)
    {
        return 0;
    }

    if (unit->flight_delta != 0)
    {
        return board::withHeading(unit->flight_delta > 0 ? motion_rules::climbing : motion_rules::descending,
                                  board::heading(unit->position.facing));
    }

    if (unit->route.turning)
    {
        return unit->route.heading;
    }

    if (unit->route.active && !unit->isSquad())
    {
        return board::standing(board::heading(unit->position.facing));
    }

    if (unit->recoil != 0)
    {
        const bool addDugIn =
            unit->dugIn && unit->isSquad() && (binary::masked(unit->recoil, static_cast<unsigned>(board::dugIn)) == 0);
        return board::withHeading(unit->recoil + (addDugIn ? board::dugIn : 0), board::heading(unit->position.facing));
    }

    if (unit->digging)
    {
        return board::digPose;
    }

    if (unit->dugIn)
    {
        return board::withHeading(board::dugIn, board::heading(unit->position.facing));
    }

    if (unit->isSquad() && unit->route.active)
    {
        return unit->members.at(board::leader).action;
    }

    return board::heading(unit->position.facing);
}

namespace
{

/* A new run consumes its first SET frame immediately. Re-entering the callback does not
   charge the same elapsed time twice. */
void advanceWalkingMember(Unit * unit, UnitView & unitView, int i, bool ready, const UnitTiming & timing, Member * member)
{
    if ((member->x == member->end_x) && (member->y == member->end_y))
    {
        const int action = member->action;
        const int frame = member->frame < walkingSteps(timing, action).count ? member->frame : 0;
        /* Poll at the leader's last walking bearing. A first-half wait can outlast the route that
           installed it. */
        const int bearing = (i == board::leader) && (unit->second_half == 0) ? board::heading(member->action)
                                                                             : board::heading(unit->position.facing);
        nextRun(member, bearing, unit->squad_pose, false);

        /* When the children are ready, skip the idle pose. Continuing on the same bearing retains
           the next SET step. */
        if ((i == board::leader) && !member->walking && (unit->second_half == 0) && ready)
        {
            member->action = action;
            member->frame = frame;
        }

        unit->squad_x.at(i) = static_cast<int16_t>(member->goal_x);
        unit->squad_y.at(i) = static_cast<int16_t>(member->goal_y);

        /* Switching to idle before posing preserves the leader's next walking frame index. */
        if ((i == board::leader) && !member->walking && (unit->second_half != 0))
        {
            const int dir = board::heading(unit->position.facing);
            const MotionStep & idle = timing.idle.at(timing.idleStart.at(dir) + frame);

            /* A waiting leader installs the idle step even with a route remaining. Its
               displacement changes the origin of the next run. A direct chain skips it. */
            if ((unit->route.count == 0) || !ready)
            {
                member->x += idle.dx;
                member->y += idle.dy;
            }

            unitView.next_pose.at(i) = (frame < timing.idleCount.at(dir)) && (frame == 1);
            /* Check the action length after consuming this step, even if the step belongs to the next
               contiguous action. */
            unitView.pose_frame.at(i) = frame;
        }

        return;
    }

    const auto & steps = walkingSteps(timing, member->action);
    const int index = member->frame < steps.count ? member->frame : 0;
    const MotionStep & step = steps.steps.at(index);
    member->frame = index + 1;
    member->x += step.dx;
    member->y += step.dy;
    member->delay += step.ms + unit->memberDelays.at(i);
}

void advanceMember(Unit * unit, UnitView & unitView, int i, int elapsed, bool ready)
{
    const UnitTiming & timing = memberTiming(unit->timing, i);
    Member * member = &unit->members.at(i);

    if (member->delay != 0)
    {
        member->delay -= elapsed;
    }

    while (member->walking && (member->delay <= 0))
    {
        advanceWalkingMember(unit, unitView, i, ready, timing, member);
    }
}

void advancePollPose(const Unit * unit, UnitView & unitView)
{
    const int dir = board::heading(unit->position.facing);
    const int next = unitView.pose_frame.at(board::leader) + 1;
    unitView.pose_frame.at(board::leader) = next < unit->timing->idleCount.at(dir) ? next : 0;
    unitView.next_pose.at(board::leader) = false;
}

} // namespace

bool walkTick(Unit * unit, UnitView & unitView, int elapsed)
{
    bool ready = true;
    bool idle = true;

    /* On a zero-time retry the leader is the only sprite being retried;
       the four children precede it in the linked list. */
    for (int i = 3; (elapsed != 0) && (i >= 0); i--)
    {
        if (!unit->isAlive(i))
        {
            continue;
        }

        const Member * member = &unit->members.at(i);
        advanceMember(unit, unitView, i, elapsed, false);

        if (!member->walking)
        {
            continue;
        }

        idle = false;

        /* The pose words at +4/+8 hold the run endpoint, not the displayed pixel. */
        if ((member->end_x != member->goal_x) || (member->end_y != member->goal_y))
        {
            ready = false;
        }
    }

    Member * leader = &unit->members.at(board::leader);

    if (leader->wait != 0)
    {
        if (leader->wait > 0)
        {
            /* Clamp the delay before subtracting elapsed time from the pose duration. With a long idle
               frame, the expiry tick installs a second step and the completion callback waits until
               the next tick. */
            leader->wait -= elapsed;

            if (leader->wait <= 0)
            {
                advancePollPose(unit, unitView);
                leader->wait = -elapsed;
            }

            return false;
        }

        if (!idle)
        {
            leader->wait = board::stepDelayMs;
            /* Each timed poll installs another idle step at the same
               anchor, retaining the next index until the children stop. */
            advancePollPose(unit, unitView);
            return false;
        }

        leader->wait = 0;

        /* A timed pose still blocks chaining at completion. The slow route poll must search again
           from this cell. */
        if ((unit->second_half != 0) && (unit->route.count != 0))
        {
            unit->route.resume = true;
            unit->route.count = 0;
            unit->position.facing = board::standing(board::heading(unit->position.facing));
        }
    }

    advanceMember(unit, unitView, 4, elapsed, ready);

    if (leader->walking)
    {
        return false;
    }

    if (ready || ((unit->second_half != 0) && (unit->route.count == 0)))
    {
        return true;
    }

    leader->wait = board::stepDelayMs;

    /* Switching to idle before the 150 ms pose lets the retry consume the retained walking
       index before wrapping. */
    if (unit->second_half != 0)
    {
        advancePollPose(unit, unitView);
    }

    return false;
}
