#include "fl/battle/pose.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/reader.hpp"
#include <array>

namespace
{

constexpr int climbing = 0x800;
constexpr int descending = 0x1000;

} // namespace

int unitFrame(const Unit & unit)
{
    if (unit.recallFrame != 0)
    {
        return unit.recallFrame;
    }

    if (unit.transferAction != 0)
    {
        return unit.transferAction;
    }

    if (unit.embarkedPose)
    {
        return 0;
    }

    if (unit.flightDelta != 0)
    {
        return board::withHeading(unit.flightDelta > 0 ? climbing : descending, board::heading(unit.position.facing));
    }

    const bool walking = unit.isSquad() && unit.route.active;

    if (unit.route.rotating)
    {
        return walking ? board::standing(unit.route.heading) : unit.route.heading;
    }

    if (unit.route.active && !unit.isSquad())
    {
        return board::standing(board::heading(unit.position.facing));
    }

    if (unit.recoil != 0)
    {
        const bool addEntrenched =
            unit.entrenched && unit.isSquad() && (binary::masked(unit.recoil, static_cast<unsigned>(board::entrenched)) == 0);
        return board::withHeading(unit.recoil + (addEntrenched ? board::entrenched : 0), board::heading(unit.position.facing));
    }

    if (unit.entrenching)
    {
        return board::entrenchedPose;
    }

    if (unit.entrenched)
    {
        return board::withHeading(board::entrenched, board::heading(unit.position.facing));
    }

    if (walking)
    {
        return unit.squadMembers.at(board::squadLeader).action;
    }

    return board::heading(unit.position.facing);
}
