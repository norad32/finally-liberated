#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/runtime.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

/* After fifty misses scan in file order, then broaden the nationality mask. Recycle the pool
   once before using the fallback. */
std::array<char, record_size::rosterNameBytes>
chooseName(Random * random, Reader pool, storage::Buffer<uint8_t> & used, uint32_t mask)
{
    constexpr auto recordBytes = record_size::detachmentCommanderBytes;
    constexpr std::array<char, record_size::rosterNameBytes> fallback{"Eberhardt"};
    constexpr size_t randomAttempts = 50;
    const size_t count = pool.left / recordBytes;

    if ((count == 0) || (count > used.view().size()))
    {
        return fallback;
    }

    const std::span records{pool.p, pool.left};
    bool recycled = false;

    for (;;)
    {
        for (size_t i = 0; i < randomAttempts + count; i++)
        {
            const size_t j = i < randomAttempts ? drawAt(random, "add_detachment:1") % count : i - randomAttempts;
            const auto row = records.subspan(recordBytes * j, recordBytes);
            Reader record = {.p = row.data(), .left = row.size(), .failed = false};

            if ((used.at(j) == 0U) && ((dword(&record) & mask) != 0U))
            {
                used.at(j) = 1;
                return text::field<record_size::titleBytes>(row.last(record_size::titleBytes));
            }
        }

        constexpr uint32_t firstArmyType = 0x0f000000U;
        constexpr uint32_t secondArmyType = 0xf0000000U;
        constexpr uint32_t otherArmyTypes = 0x00ff0000U;
        uint32_t broad = otherArmyTypes;

        if ((mask & firstArmyType) != 0U)
        {
            broad = firstArmyType;
        }
        else if ((mask & secondArmyType) != 0U)
        {
            broad = secondArmyType;
        }

        if (mask == broad)
        {
            if (recycled)
            {
                return fallback;
            }

            std::ranges::fill(used.view().first(count), 0);
            recycled = true;
        }

        mask = broad;
    }
}
