#pragma once

#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/edited_battle.hpp"
#include "support/sprite_files.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace test_support
{

struct InfantryBattle : EditedBattle
{
    InfantryBattle()
    {
        type.flags = unit_type_flag::infantry;
        for (auto & unit : game->session.allUnits())
        {
            unit.flags |= unit_flag::squad;
            unit.squadMemberDelays.fill(1);
        }

        constexpr std::array<int16_t, 8> dx{0, 2, 2, 2, 0, -2, -2, -2};
        constexpr std::array<int16_t, 8> dy{-2, -1, 0, 1, 2, 1, 0, -1};
        std::vector<Action> squad{{.key = board::entrenchedPose, .steps = {{}}}, {.key = 8, .steps = std::vector<Step>(8)}};
        for (uint32_t facing = 0; facing < 8; facing++)
        {
            for (const auto base : {0U, 0x20U, 0x200U, 0x400U, 0x1000U, 0x1020U, 0x1200U, 0x1400U})
            {
                squad.push_back({.key = base + facing, .steps = {{}}});
            }
            const Step step{.dx = dx.at(facing), .dy = dy.at(facing)};
            squad.push_back({.key = 16 + facing, .steps = std::vector<Step>(8, step)});
        }
        REQUIRE(std::filesystem::create_directory(root / "set"));
        write("set/set0001.bin", actionSet(squad));
    }
};

} // namespace test_support
