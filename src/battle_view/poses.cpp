#include "fl/battle_view/poses.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/game.hpp"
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
        unitView.poseFrame.at(board::leader) = 0;
        unitView.poseDelay.at(board::leader) = 0;
    }
}

template <typename Unseen>
void pose(Game & /*game*/, const Unseen & /*event*/)
{
}

void pose(Game & game, const battle_event::ModelsPlaced & event)
{
    restart(game.session.unitViews.at(event.unitIndex));
}

// A model whose place stays the same goes on with its next frame.
void pose(Game & game, const battle_event::SquadSnapped & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int heading = board::heading(unit.position.facing);
    std::array<int, board::squadMembers> next{};

    for (size_t i = 0; unit.isSquad() && (i < next.size()); i++)
    {
        const bool changed = (i != board::leader) && (event.followersWereDugIn != unit.dugIn);

        if (!unit.isAlive(i) || (unitView.poseDelay.at(i) <= 0) || changed)
        {
            continue;
        }

        const UnitTiming & timing = memberTiming(unit.timing, static_cast<int>(i));
        const int length = unit.dugIn ? timing.dugIn.at(heading).count : timing.idleCount.at(heading);

        if (length != 0)
        {
            next.at(i) = (unitView.poseFrame.at(i) + 1) % length;
        }
    }

    restart(unitView);

    for (size_t i = 0; i < next.size(); i++)
    {
        if (event.previousPlaces.at(i) == unit.scatter.at(i))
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

// The crew of a vehicle starts its idle animation again on every tile.
void pose(Game & game, const battle_event::TileEntered & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    restartVehicle(unit, game.session.viewOf(unit));
}

void pose(Game & game, const battle_event::LeaderStopped & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int length = memberTiming(unit.timing, board::leader).idleCount.at(board::heading(unit.position.facing));
    unitView.nextPose.at(board::leader) = (event.frame == 1) && (event.frame < length);
    // The frame can lie beyond the end of the idle animation, in the one that follows it.
    unitView.poseFrame.at(board::leader) = event.frame;
}

void pose(Game & game, const battle_event::LeaderWaited & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int next = unitView.poseFrame.at(board::leader) + 1;
    unitView.poseFrame.at(board::leader) = next < unit.timing->idleCount.at(board::heading(unit.position.facing)) ? next : 0;
    unitView.nextPose.at(board::leader) = false;
}

void pose(Game & game, const battle_event::RecoilStarted & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);

    if (!unit.isSquad())
    {
        unitView.poseDelay.at(board::leader) = -event.durationMs;
        return;
    }

    for (size_t i = 0; i < unitView.poseDelay.size(); i++)
    {
        unitView.poseDelay.at(i) = -event.durationMs - (event.frames * unit.memberDelays.at(i));
    }
}

void pose(Game & game, const battle_event::ModelFell & event)
{
    game.session.unitViews.at(event.unitIndex).fallen.at(event.member) = event.fallenIndex + 1;
}

// Shows the damage with the next idle frame, after the time left on the current one.
void pose(Game & game, const battle_event::ChannelDamaged & event)
{
    const Unit & unit = game.session.units.at(event.unitIndex);
    UnitView & unitView = game.session.viewOf(unit);
    const int length = unit.timing->idleCount.at(board::heading(unit.position.facing));

    if ((unitView.poseDelay.at(board::leader) > 0) && (length > 1))
    {
        unitView.poseFrame.at(board::leader) = (unitView.poseFrame.at(board::leader) + 1) % length;
    }
}

void pose(Game & game, const battle_event::AircraftLaunched & event)
{
    game.session.unitViews.at(event.unitIndex).returning = {};
}

void pose(Game & game, const battle_event::AircraftRecalled & event)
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
