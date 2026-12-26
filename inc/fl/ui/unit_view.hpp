#pragma once

#include "fl/battle/unit.hpp"
#include <array>
#include <cstdint>

struct UnitView
{
    int displayed_recoil{};
    int displayed_time{};
    std::array<int, game_limits::squadMembers> fallen{}; /* one-based battle-list index for each reused child sprite */
    std::array<bool, game_limits::squadMembers> next_pose{};
    std::array<std::array<int8_t, 2>, game_limits::squadMembers> scatter{};
    std::array<std::array<int8_t, 2>, game_limits::squadMembers> displayed_scatter{};
    bool child_cover{};
    bool pose_pending{};
    int motion_level{};
    unsigned motion_token{};
    std::array<int, game_limits::squadMembers> pose_frame{};
    std::array<int, game_limits::squadMembers> pose_delay{};
    // The sortie is already parked for orders and saves while its SET
    // continues travelling to the edge of the battlefield.
    struct ReturnFlight
    {
        int x{};
        int ground{};
        int distance{};
        int remaining{};
        int delay{};
        int frame{};
    } returning;
};
