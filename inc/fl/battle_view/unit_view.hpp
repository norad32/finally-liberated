#pragma once

#include "fl/battle/unit.hpp"
#include <array>
#include <cstdint>

struct UnitView
{
    int displayedRecoil{};
    int displayedTime{};
    std::array<int, game_limits::squadMembers>
        lossIndices{}; /* one-based battle-list index for each reused squad member sprite */
    std::array<uint32_t, game_limits::squadMembers> fallStart{};
    std::array<uint8_t, game_limits::squadMembers> fallDelay{};
    std::array<bool, game_limits::squadMembers> nextPose{};
    std::array<std::array<int8_t, 2>, game_limits::squadMembers> displayedMemberOffsets{};
    bool posePending{};
    int motionLevel{};
    unsigned motionToken{};
    std::array<int, game_limits::squadMembers> poseFrame{};
    std::array<int, game_limits::squadMembers> poseDelay{};
    // The flyer is already parked for orders and saves while its SET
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
