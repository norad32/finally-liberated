#include "fl/battle/squad_layout.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstdint>

void positionSquadMembers(Unit & unit, CosmeticRandom random)
{
    unit.squadMembersEntrenched = unit.entrenched;

    if (!unit.isSquad())
    {
        return;
    }

    const int d = binary::masked(unit.position.facing, 3U);
    const int w = (d != 0) ? 2 : 1;
    const int h = static_cast<int>(d != 2) + static_cast<int>(d == 0);

    for (int i = 0; i < board::squadMembers; i++)
    {
        unit.memberOffsets.at(i).front() = static_cast<int8_t>((random.draw("jitter_figures:1") % ((2 * w) + 1)) - w);
        unit.memberOffsets.at(i).at(1) = static_cast<int8_t>((random.draw("jitter_figures:2") % ((2 * h) + 1)) - h);
    }
}

void positionSquadMembers(BattleGame & game, Unit & unit)
{
    game.events(battle_event::SquadMembersPlaced{.unitIndex = game.battlefield.unitIndex(unit)});
    positionSquadMembers(unit, CosmeticRandom{game.random});
}

Pixel memberOffset(const Unit & unit, int squadMember)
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
    const int facing = unit.route.inPlace && unit.route.rotating ? unit.route.facing : unit.position.facing;
    const int spriteFacing = board::facing((unit.transferAction != 0) ? unit.transferAction : facing);
    const int j = (squadMember + 1) % 5;
    return {
        .x = dx.at(spriteFacing).at(j) + unit.memberOffsets.at(squadMember).front(),
        .y = dy.at(spriteFacing).at(j) + unit.memberOffsets.at(squadMember).at(1),
    };
}
