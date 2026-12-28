#pragma once

#include "fl/battle/limits.hpp"
#include "fl/battle/regiment_roster.hpp" // IWYU pragma: export
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct Catalogue;
struct DetachmentCard;

// Labels have variable lengths. Keep the original header, including
// opaque bytes, even when a company changes regiment or company slot.
struct CompanyRecord
{
    std::vector<uint8_t> bytes;
    size_t header{};
};

/* Strategic reserve order is independent of the tactical player table
   and each region's arrival-ordered chain of map markers. */
struct CampaignRegiment
{
    std::vector<uint8_t> source; // The regiment as the save stores it.
    std::array<CompanyRecord, 4> originals{};
    RegimentRoster roster{};
    std::array<char, record_size::titleBytes> name{};
    std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels{};
    int actions{};
    int companies{};
    std::array<int, map_limits::detachmentSlots> detachmentSlots{};
    std::array<uint8_t, map_limits::detachmentSlots> company{};
    std::array<const DetachmentCard *, map_limits::detachmentSlots> cards{};
};

// The decoded regiment borrows its source bytes and detachment cards from the caller.
[[nodiscard]] bool readCampaignRegiment(CampaignRegiment * campaignRegiment, Reader * reader, const Catalogue * catalogue);
