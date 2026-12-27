#include "fl/battle/squad_layout.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstdint>
#include <cstring>

void scatterSquadMembers(Battlefield & battlefield, const Unit & unit, CosmeticRandom random)
{
    UnitView & unitView = battlefield.viewOf(unit);
    unitView.childDugIn = unit.dugIn;
    memset(unitView.nextPose.data(), 0, sizeof unitView.nextPose);
    memset(unitView.poseFrame.data(), 0, sizeof unitView.poseFrame);
    memset(unitView.poseDelay.data(), 0, sizeof unitView.poseDelay);

    if (!unit.isSquad())
    {
        return;
    }

    const int d = binary::masked(unit.position.facing, 3U);
    const int w = (d != 0) ? 2 : 1;
    const int h = static_cast<int>(d != 2) + static_cast<int>(d == 0);

    for (int i = 0; i < board::squadMembers; i++)
    {
        unitView.scatter.at(i).front() = static_cast<int8_t>((random.draw("jitter_figures:1") % ((2 * w) + 1)) - w);
        unitView.scatter.at(i).at(1) = static_cast<int8_t>((random.draw("jitter_figures:2") % ((2 * h) + 1)) - h);
    }
}

Pixel memberOffset(const Unit & unit, const UnitView & unitView, int member)
{
    static constexpr std::array<std::array<int, 5>, 8> dx = {
        {
            {-16, 0, -8, 8, 16},
            {-8, 0, -9, -1, 8},
            {0, 0, -10, -10, 0},
            {8, 0, -1, -9, -8},
            {16, 0, 8, -8, -16},
            {8, 0, 9, 1, -8},
            {0, 0, 10, 10, 0},
            {-8, 0, 1, 9, 8},
        },
    };
    static constexpr std::array<std::array<int, 5>, 8> dy = {
        {
            {0, 0, 6, 6, 0},
            {-4, 0, 0, 5, 4},
            {-8, 0, -4, 4, 8},
            {-4, 0, -5, 0, 4},
            {0, 0, -6, -6, 0},
            {4, 0, 0, -5, -4},
            {8, 0, 4, -4, -8},
            {4, 0, 5, 0, -4},
        },
    };
    const int facing = unit.route.inPlace && unit.route.rotating ? unit.route.heading : unit.position.facing;
    const int dir = board::heading((unit.transferAction != 0) ? unit.transferAction : facing);
    const int j = (member + 1) % 5;
    return {
        .x = dx.at(dir).at(j) + unitView.scatter.at(member).front(),
        .y = dy.at(dir).at(j) + unitView.scatter.at(member).at(1),
    };
}
