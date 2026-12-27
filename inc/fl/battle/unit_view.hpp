#pragma once

#include "fl/battle/unit.hpp"
#include <array>
#include <cstdint>

struct UnitView
{
    int displayedRecoil{};
    int displayedTime{};
    std::array<int, game_limits::squadMembers> fallen{}; /* one-based battle-list index for each reused child sprite */
    std::array<bool, game_limits::squadMembers> nextPose{};
    std::array<std::array<int8_t, 2>, game_limits::squadMembers> scatter{};
    std::array<std::array<int8_t, 2>, game_limits::squadMembers> displayedScatter{};
    bool childDugIn{};
    bool posePending{};
    int motionLevel{};
    unsigned motionToken{};
    std::array<int, game_limits::squadMembers> poseFrame{};
    std::array<int, game_limits::squadMembers> poseDelay{};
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
