#pragma once

#include "fl/battle/limits.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstdint>

struct PlayerRoster
{
    std::array<std::array<char, record_size::rosterNameBytes>, map_limits::detachmentSlots> names;
    std::array<std::array<uint8_t, map_limits::leaderBytes>, 4> leader;
    uint8_t mask;
    uint8_t current_company;
    std::array<uint8_t, 4> current_slot;
    std::array<uint8_t, 4> next_serial;
    std::array<uint8_t, map_limits::detachmentSlots> serial;
    uint8_t region;
    std::array<uint8_t, map_limits::detachmentSlots> tail;
    std::array<uint8_t, map_limits::detachmentSlots> experience;
    std::array<uint8_t, map_limits::detachmentSlots> strength;
    std::array<uint8_t, map_limits::detachmentSlots> status;
    std::array<uint8_t, map_limits::detachmentSlots> understrength;
    std::array<uint32_t, map_limits::detachmentSlots> live;
    int budget;
};
