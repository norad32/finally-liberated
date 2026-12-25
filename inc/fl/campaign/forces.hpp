#pragma once

#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct Catalog;
struct DetachmentCard;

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

// Labels have variable lengths. Keep the original header, including
// opaque bytes, even when a company changes regiment or slot.
struct CompanyRecord
{
    std::vector<uint8_t> bytes;
    size_t header{};
};

/* Strategic reserve order is independent of the tactical player table
   and each region's arrival-ordered chain of map markers. */
struct CampaignForce
{
    Reader source{};
    std::array<CompanyRecord, 4> originals{};
    PlayerRoster roster{};
    std::array<char, record_size::titleBytes> name{};
    std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels{};
    int actions{};
    int companies{};
    std::array<int, map_limits::detachmentSlots> slots{};
    std::array<uint8_t, map_limits::detachmentSlots> company{};
    std::array<const DetachmentCard *, map_limits::detachmentSlots> cards{};
};

// The decoded force borrows its source bytes and detachment cards from the caller.
[[nodiscard]] bool readForce(CampaignForce * force, Reader * reader, const Catalog * catalog);
