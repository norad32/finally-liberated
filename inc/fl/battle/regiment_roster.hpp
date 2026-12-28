#pragma once

#include "fl/battle/limits.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstdint>

struct RegimentRoster
{
    std::array<std::array<char, record_size::rosterNameBytes>, map_limits::detachmentSlots> detachmentCommanders;
    std::array<std::array<uint8_t, map_limits::companyCommanderBytes>, 4> companyCommander;
    uint8_t mask;
    uint8_t currentCompany;
    std::array<uint8_t, 4> currentDetachmentSlot;
    std::array<uint8_t, 4> nextSerial;
    std::array<uint8_t, map_limits::detachmentSlots> serial;
    uint8_t region;
    std::array<uint8_t, map_limits::detachmentSlots> tail;
    std::array<uint8_t, map_limits::detachmentSlots> experience;
    std::array<uint8_t, map_limits::detachmentSlots> strength;
    std::array<uint8_t, map_limits::detachmentSlots> status;
    std::array<uint8_t, map_limits::detachmentSlots> hasMissingUnits;
    std::array<uint32_t, map_limits::detachmentSlots> live;
    int resourcePoints;
};
