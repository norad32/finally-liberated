#pragma once

#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include <cstdint>
#include <vector>

namespace test_support
{

// A regiment with one company and one detachment, or an empty one.
inline std::vector<uint8_t> regiment(int region, bool manned, int actions)
{
    namespace roster_file = save_io::roster_file;
    roster_file::RegimentRecord record;
    record.companies = record.companyMask = static_cast<uint8_t>(manned);
    record.region = static_cast<uint8_t>(region);
    record.actions = static_cast<uint8_t>(actions);

    for (auto & strip : record.places)
    {
        strip.fill({.x = 10, .y = 10, .facing = 4});
    }

    auto bytes = save_io::encode(record);
    if (manned)
    {
        constexpr uint16_t card = 123;
        bytes.insert(bytes.end(), {1, 'A', 0});
        bytes.append_range(
            save_io::encode(roster_file::CompanyRecord{.detachments = 1, .detachmentSlotMask = 1, .nextSerial = 2}));
        bytes.append_range(
            save_io::encode(roster_file::DetachmentRecord{.serial = 1, .strength = 1, .live = {0x80, 0, 0}, .card = card}));
    }

    return bytes;
}

} // namespace test_support
