#include "fl/battle_view/poses.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/game.hpp"
#include "fl/ui/battle_view.hpp"
#include <array>
#include <cstddef>
#include <variant>

namespace
{

void restart(UnitView & unitView)
{
    unitView.nextPose.fill(false);
    unitView.poseFrame.fill(0);
    unitView.poseDelay.fill(0);
}

void restartVehicle(const Unit & unit, UnitView & unitView)
{
    if (!unit.isSquad())
    {
        unitView.poseFrame.at(board::squadLeader) = 0;
        unitView.poseDelay.at(board::squadLeader) = 0;
    }
}

template <typename Unseen>
void pose(Game & /*game*/, const Unseen & /*event*/)
{
}

void pose(Game & game, const battle_event::SquadMembersPlaced & event)
{
    restart(game.session.unitViews.at(event.unitIndex));
}

void pose(Game & game, const battle_event::SquadSnapped & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int facing = board::facing(unit.position.facing);
    std::array<int, board::squadMembers> next{};

    for (size_t i = 0; unit.isSquad() && (i < next.size()); i++)
    {
        const bool changed = (i != board::squadLeader) && (event.squadMembersWereEntrenched != unit.entrenched);

        if (!unit.isAlive(i) || (unitView.poseDelay.at(i) <= 0) || changed)
        {
            continue;
        }

        const UnitTiming & timing = squadMemberTiming(unit.timing, static_cast<int>(i));
        const int length = unit.entrenched ? timing.entrenched.at(facing).count : timing.idleCount.at(facing);

        if (length != 0)
        {
            next.at(i) = (unitView.poseFrame.at(i) + 1) % length;
        }
    }

    restart(unitView);

    for (size_t i = 0; i < next.size(); i++)
    {
        if (event.previousPlaces.at(i) == unit.memberOffsets.at(i))
        {
            unitView.poseFrame.at(i) = next.at(i);
        }
    }
}

void pose(Game & game, const battle_event::ArrivedUnseen & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    restartVehicle(unit, unitView);
    unitView.posePending = true;
}

void pose(Game & game, const battle_event::TileEntered & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    restartVehicle(unit, game.session.viewOf(unit));
}

void pose(Game & game, const battle_event::SquadLeaderStopped & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int length = squadMemberTiming(unit.timing, board::squadLeader).idleCount.at(board::facing(unit.position.facing));
    unitView.nextPose.at(board::squadLeader) = (event.frame == 1) && (event.frame < length);
    // The frame can lie beyond the end of the idle animation, in the one that follows it.
    unitView.poseFrame.at(board::squadLeader) = event.frame;
}

void pose(Game & game, const battle_event::SquadLeaderWaited & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int next = unitView.poseFrame.at(board::squadLeader) + 1;
    unitView.poseFrame.at(board::squadLeader) =
        next < unit.timing->idleCount.at(board::facing(unit.position.facing)) ? next : 0;
    unitView.nextPose.at(board::squadLeader) = false;
}

void pose(Game & game, const battle_event::RecoilStarted & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);

    if (!unit.isSquad())
    {
        unitView.poseDelay.at(board::squadLeader) = -event.durationMs;
        return;
    }

    for (size_t i = 0; i < unitView.poseDelay.size(); i++)
    {
        unitView.poseDelay.at(i) = -event.durationMs - (event.frames * unit.squadMemberDelays.at(i));
    }
}

void pose(Game & game, const battle_event::SquadMemberFell & event)
{
    UnitView & view = game.session.unitViews.at(event.unitIndex);
    view.lossIndices.at(event.squadMember) = event.lossIndex + 1;
    view.fallStart.at(event.squadMember) = game.session.battleView->animationTime;
    view.fallDelay.at(event.squadMember) = game.session.units.at(event.unitIndex).squadMemberDelays.at(event.squadMember);
}

void pose(Game & game, const battle_event::SystemDamaged & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int length = unit.timing->idleCount.at(board::facing(unit.position.facing));

    if ((unitView.poseDelay.at(board::squadLeader) > 0) && (length > 1))
    {
        unitView.poseFrame.at(board::squadLeader) = (unitView.poseFrame.at(board::squadLeader) + 1) % length;
    }
}

void pose(Game & game, const battle_event::FlyerLaunched & event)
{
    game.session.unitViews.at(event.unitIndex).returning = {};
}

void pose(Game & game, const battle_event::FlyerRecalled & event)
{
    game.session.unitViews.at(event.unitIndex).returning = {
        .x = event.x,
        .ground = event.ground,
        .distance = event.distance,
        .remaining = event.distance,
        .delay = 1,
    };
}

} // namespace

void battle_poses::listen(Game & game)
{
    game.events.add([&game](const Event & event)
                    { std::visit([&game](const auto & occurred) { pose(game, occurred); }, event); });
}
