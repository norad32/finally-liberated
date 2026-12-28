#pragma once

#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

struct Regiment
{
    std::array<size_t, 4> companyOffset;
    std::array<int16_t, map_limits::detachmentSlots> keys;
    std::array<uint8_t, map_limits::detachmentSlots> detachmentSlots;
    std::array<uint8_t, map_limits::detachmentSlots> strength;
    std::array<uint8_t, map_limits::detachmentSlots> company;
    uint8_t companies;
    std::array<uint32_t, map_limits::detachmentSlots> live;
    std::array<uint8_t, map_limits::detachmentSlots> serial;
    std::array<uint8_t, map_limits::detachmentSlots> experience;
    std::array<std::array<uint8_t, map_limits::companyCommanderBytes>, 4> companyCommanders;
    std::array<uint8_t, 4> cursor;
    std::array<uint8_t, 4> nextSerial;
    std::array<uint8_t, map_limits::detachmentSlots> tail;
    std::array<size_t, map_limits::detachmentSlots> detachmentRecordOffset;
    std::array<std::array<char, record_size::rosterNameBytes>, map_limits::detachmentSlots> detachmentCommanders;
    std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels;
    using Strip = std::array<Position, record_size::unitsPerCard>;
    std::array<Strip, map_limits::detachmentSlots> strips;
    int detachmentCount;
};

struct Region
{
    std::array<char, map_limits::regionTextBytes> label;
    std::array<char, map_limits::regionTextBytes> text;
    std::array<char, map_limits::regionTextBytes> map;
    int8_t income;
    std::array<int8_t, record_size::directions> neighbours;
    int32_t x;
    int32_t y;
    uint16_t scenario;
    std::array<uint32_t, map_limits::rewardSlots> rewards;
    uint32_t rewardCount;
    std::array<std::array<uint32_t, 2>, map_limits::objectiveSlots> objectives;
    uint32_t objectiveCount;
    uint8_t enemies;
    uint8_t chosen;
    bool stacked;
    bool garrisonDefeated;
    Regiment enemy;
    std::array<std::array<uint32_t, 2>, map_limits::objectiveSlots> mapObjectives; // A battle can reorder its own list.
    // Regiments as the save stores them.
    std::vector<uint8_t> rewardRegiment; // Joins the player who conquers the region.
    std::vector<uint8_t> garrisonData;   // Always here.
    std::vector<uint8_t> mobile; // On its way. It fights first and deploys on the places of the one that is always here.
    int mobileCardKey;
    uint8_t mobileKind;
    uint32_t scenes;
    uint8_t garrisonCount;
};
