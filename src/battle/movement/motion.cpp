#include "battle/movement/motion.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <algorithm>
#include <array>
#include <cstdint>

namespace
{

constexpr int restingSquad = 0x1600;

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

void nextRun(SquadMember & squadMember, int savedFacing, int pose, bool firstSquadLeader)
{
    int x{};
    int y{};
    const int d = approach(squadMember.goalX - squadMember.x, squadMember.goalY - squadMember.y, pose, &x, &y);
    squadMember.walking = d >= 0;
    const int action = squadMember.walking ? board::withFacing(pose, d) : savedFacing;

    if (action != squadMember.action)
    {
        squadMember.frame = 0;
    }

    squadMember.action = action;
    squadMember.delay = squadMember.wait = 0;

    if (!squadMember.walking)
    {
        squadMember.goalX = squadMember.x;
        squadMember.goalY = squadMember.y;
        return;
    }

    squadMember.endX = squadMember.x + x;
    squadMember.endY = squadMember.y + y;

    if (!firstSquadLeader &&
        (approach(squadMember.goalX - squadMember.endX, squadMember.goalY - squadMember.endY, pose, &x, &y) < 0))
    {
        squadMember.goalX = squadMember.endX;
        squadMember.goalY = squadMember.endY;
    }
}

void captureSquadPositions(const Battlefield & battlefield, Unit & unit)
{
    const int x = unit.position.x * board::tilePixels;
    const int y = groundY(battlefield.map, unit.position);

    for (int i = 0; i < board::squadMembers; i++)
    {
        const Pixel offset = memberOffset(unit, i);
        unit.squadMembers.at(i) = SquadMember{.x = x + offset.x, .y = y + offset.y};
    }
}

} // namespace

void rotateSelected(Battlefield & battlefield, int targetFacing)
{
    Unit & unit = battlefield.units.at(battlefield.selected);

    if (unit.isSquad() && !unit.arrived && !unit.entrenched)
    {
        captureSquadPositions(battlefield, unit);
    }

    // The facing dial and requested facing change immediately, the pose on the next route poll.
    const int facing = board::facing(unitFrame(unit));
    unit.position.facing = board::withFacing(unit.position.facing, targetFacing);
    unit.route = Route{.facing = facing, .goal = unit.position, .rotating = true, .inPlace = true};
    battlefield.battle->activity.move();
}

/* Start at the displayed positions, even if the previous step rounded
   short of a requested pixel. The second half gets new member offsets. */
void startWalk(BattleGame & game, Unit & unit, bool second, int slope)
{
    const Battlefield & battlefield = game.battlefield;
    unit.entrenched = false;
    const Position position = unit.position;
    const Position q = unit.route.next;
    const int d = board::facing(q.facing);

    if ((slope != 0) && ((unit.timing->drive.at(slope).at(d).count == 0) ||
                         (squadMemberTiming(unit.timing, 0).drive.at(slope).at(d).count == 0)))
    {
        slope = 0;
    }

    constexpr std::array<int, 3> walkModes{16, 0x2008, 0x4008};
    const int pose = board::withFacing(walkModes.at(slope), d);
    int x = position.x * board::tilePixels;
    int y = groundY(battlefield.map, position);
    bool centred = false;

    if (!second)
    {
        if (!unit.arrived)
        {
            captureSquadPositions(battlefield, unit);
        }

        const Tile * fromTile = mapTile(battlefield.map, position.x, position.y);
        const Tile * toTile = mapTile(battlefield.map, q.x, q.y);
        constexpr int crossingShift = 8;
        centred =
            (binary::parity(d) != 0) && (((fromTile->crossings & binary::bit(crossingShift + (d / 2))) != 0) ||
                                         ((toTile->crossings & binary::bit(crossingShift + (board::opposite(d) / 2))) != 0));
        x += (q.x - position.x) * board::halfTile;
        y += ((q.y - position.y) * board::halfTile) + ((binary::parity(position.x) - binary::parity(q.x)) * board::quarterTile);

        /* Only the midpoint follows the slope. Keep the destination at the projected tile centre
           even when walking on a slope. */
        if (slope == 1)
        {
            y -= board::quarterTile;
        }
        else if (slope == 2)
        {
            y += board::quarterTile;
        }
    }

    unit.position.facing = q.facing;
    unit.arrived = false;
    positionSquadMembers(game, unit);

    for (int i = 0; i < board::squadMembers; i++)
    {
        if (!unit.isAlive(i))
        {
            continue;
        }

        SquadMember & squadMember = unit.squadMembers.at(i);
        Pixel offset;

        if (!centred)
        {
            offset = memberOffset(unit, i);
        }

        squadMember.goalX = x + offset.x;
        squadMember.goalY = y + offset.y;

        if ((i == board::squadLeader) || !squadMember.walking)
        {
            nextRun(squadMember, d, pose, i == board::squadLeader);
        }

        unit.squadX.at(i) = static_cast<int16_t>(squadMember.goalX);
        unit.squadY.at(i) = static_cast<int16_t>(squadMember.goalY);
    }

    unit.secondHalf = static_cast<int16_t>(second);
    unit.squadPose = static_cast<int16_t>(pose);
    unit.squadFlags = restingSquad;
}

void rotateSquadToFire(BattleGame & game, int priorFacing)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    Unit & unit = battlefield.units.at(battlefield.selected);

    if (!unit.isSquad() || unit.entrenched)
    {
        return;
    }

    if (!battle.activity.is(BattleActivity::RotatingToFire))
    {
        if (unit.route.inPlace && unit.route.active)
        {
            SquadMember & squadLeader = unit.squadMembers.at(board::squadLeader);
            squadLeader.goalX = squadLeader.endX = squadLeader.x;
            squadLeader.goalY = squadLeader.endY = squadLeader.y;
            squadLeader.walking = false;
            unit.route.active = false;
            unit.arrived = true;
            unit.route.finishing = battle.finishingStep = unit.areSquadMembersWalking();
        }

        return;
    }

    const int savedFacing = unit.position.facing;

    if (!unit.arrived && !unit.isWalking())
    {
        unit.position.facing = board::standing(priorFacing);
        captureSquadPositions(battlefield, unit);
        unit.position.facing = savedFacing;
    }

    const int facing = unit.route.facing;
    unit.route = Route{
        .facing = facing,
        .goal = unit.position,
        .next = unit.position,
        .active = true,
        .inPlace = true,
    };
    startWalk(game, unit, true, 0);
    unit.route.rotating = true; // Only now: the places depend on it.
    unit.squadPose = static_cast<int16_t>(board::standing(facing));
    unit.position.facing = savedFacing;
}

namespace
{

/* A new run consumes its first SET frame immediately. Re-entering the callback does not
   charge the same elapsed time twice. */
void advanceWalkingSquadMember(const BattleGame & game,
                               Unit & unit,
                               int i,
                               bool ready,
                               const UnitTiming & timing,
                               SquadMember & squadMember)
{
    if ((squadMember.x == squadMember.endX) && (squadMember.y == squadMember.endY))
    {
        const int action = squadMember.action;
        const int frame = squadMember.frame < walkingSteps(timing, action).count ? squadMember.frame : 0;
        /* Poll at the squad leader's last walking bearing. A first-half wait can outlast the route that
           installed it. */
        const int bearing = (i == board::squadLeader) && (unit.secondHalf == 0) ? board::facing(squadMember.action)
                                                                                : board::facing(unit.position.facing);
        nextRun(squadMember, bearing, unit.squadPose, false);

        /* When the other squad members are ready, skip the idle pose. Continuing on the same bearing retains
           the next SET step. */
        if ((i == board::squadLeader) && !squadMember.walking && (unit.secondHalf == 0) && ready)
        {
            squadMember.action = action;
            squadMember.frame = frame;
        }

        unit.squadX.at(i) = static_cast<int16_t>(squadMember.goalX);
        unit.squadY.at(i) = static_cast<int16_t>(squadMember.goalY);

        /* Switching to idle before posing preserves the squad leader's next walking frame index. */
        if ((i == board::squadLeader) && !squadMember.walking && (unit.secondHalf != 0))
        {
            const int facing = board::facing(unit.position.facing);
            const MotionStep & idle = timing.idle.at(timing.idleStart.at(facing) + frame);

            /* A waiting squad leader installs the idle step even with a route remaining. Its
               displacement changes the origin of the next run. A direct chain skips it. */
            if ((unit.route.count == 0) || !ready)
            {
                squadMember.x += idle.dx;
                squadMember.y += idle.dy;
            }

            game.events(battle_event::SquadLeaderStopped{.unitIndex = game.battlefield.unitIndex(unit), .frame = frame});
        }

        return;
    }

    const auto & steps = walkingSteps(timing, squadMember.action);
    const int index = squadMember.frame < steps.count ? squadMember.frame : 0;
    const MotionStep & step = steps.steps.at(index);
    squadMember.frame = index + 1;
    squadMember.x += step.dx;
    squadMember.y += step.dy;
    squadMember.delay += step.ms + unit.squadMemberDelays.at(i);
}

void advanceSquadMember(const BattleGame & game, Unit & unit, int i, int elapsed, bool ready)
{
    const UnitTiming & timing = squadMemberTiming(unit.timing, i);
    SquadMember & squadMember = unit.squadMembers.at(i);

    if (squadMember.delay != 0)
    {
        squadMember.delay -= elapsed;
    }

    while (squadMember.walking && (squadMember.delay <= 0))
    {
        advanceWalkingSquadMember(game, unit, i, ready, timing, squadMember);
    }
}

} // namespace

bool walkTick(const BattleGame & game, Unit & unit, int elapsed)
{
    const battle_event::SquadLeaderWaited waited{.unitIndex = game.battlefield.unitIndex(unit)};
    bool ready = true;
    bool idle = true;

    /* On a zero-time retry the squad leader is the only sprite being retried;
       the four other squad members precede it in the linked list. */
    for (int i = 3; (elapsed != 0) && (i >= 0); i--)
    {
        if (!unit.isAlive(i))
        {
            continue;
        }

        const SquadMember & squadMember = unit.squadMembers.at(i);
        advanceSquadMember(game, unit, i, elapsed, false);

        if (!squadMember.walking)
        {
            continue;
        }

        idle = false;

        /* The pose words at +4/+8 hold the run endpoint, not the displayed pixel. */
        if ((squadMember.endX != squadMember.goalX) || (squadMember.endY != squadMember.goalY))
        {
            ready = false;
        }
    }

    SquadMember & squadLeader = unit.squadMembers.at(board::squadLeader);

    if (squadLeader.wait != 0)
    {
        if (squadLeader.wait > 0)
        {
            /* Clamp the delay before subtracting elapsed time from the pose duration. With a long idle
               frame, the expiry tick installs a second step and the completion callback waits until
               the next tick. */
            squadLeader.wait -= elapsed;

            if (squadLeader.wait <= 0)
            {
                game.events(waited);
                squadLeader.wait = -elapsed;
            }

            return false;
        }

        if (!idle)
        {
            squadLeader.wait = board::stepDelayMs;
            /* Each timed poll installs another idle step at the same
               anchor, retaining the next index until the other squad members stop. */
            game.events(waited);
            return false;
        }

        squadLeader.wait = 0;

        /* A timed pose still blocks chaining at completion. The slow route poll must search again
           from this tile. */
        if ((unit.secondHalf != 0) && (unit.route.count != 0))
        {
            unit.route.resume = true;
            unit.route.count = 0;
            unit.position.facing = board::standing(board::facing(unit.position.facing));
        }
    }

    advanceSquadMember(game, unit, 4, elapsed, ready);

    if (squadLeader.walking)
    {
        return false;
    }

    if (ready || ((unit.secondHalf != 0) && (unit.route.count == 0)))
    {
        return true;
    }

    squadLeader.wait = board::stepDelayMs;

    /* Switching to idle before the 150 ms pose lets the retry consume the retained walking
       index before wrapping. */
    if (unit.secondHalf != 0)
    {
        game.events(waited);
    }

    return false;
}
