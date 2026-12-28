#include "fl/campaign/regions.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace
{

namespace roster_file = save_io::roster_file;

} // namespace

/* The third presence byte, not the cursor, selects the sparse children.
   Validate even skipped armies: they share the same variable-length stream. */
bool readRegiment(Reader * reader, Regiment * destination, const Catalogue * catalogue)
{
    const uint8_t * start = reader->p;
    const auto record = save_io::decode<roster_file::RegimentRecord>(*reader);

    if (!record || (record->companyMask > regiment_record::detachmentSlotMask) ||
        (std::popcount(record->companyMask) != record->companies))
    {
        return false;
    }

    if (destination != nullptr)
    {
        destination->detachmentCount = 0;
        destination->companies = record->companies;

        for (int i = 0; i < board::detachmentSlots; i++)
        {
            for (int j = 0; j < board::unitsPerCard; j++)
            {
                const auto & place = record->places.at(i).at(j);
                destination->strips.at(i).at(j) = {.x = place.x, .y = place.y, .facing = place.facing};
            }
        }
    }

    for (int i = 0; i < 4; i++)
    {
        if ((record->companyMask & binary::bit(i)) == 0U)
        {
            continue;
        }

        if (!readRegionalCompany(reader, destination, i, start, catalogue))
        {
            return false;
        }
    }

    return true;
}

bool readRegionalCompany(Reader * reader, Regiment * destination, int index, const uint8_t * army, const Catalogue * catalogue)
{
    if (destination != nullptr)
    {
        destination->companyOffset.at(index) = static_cast<size_t>(reader->p - army);
    }

    for (int j = 0; j < 2; j++)
    {
        const size_t length = byte(reader);

        if (length >= record_size::titleBytes)
        {
            return false;
        }

        const uint8_t * text = take(reader, length);

        if (text == nullptr)
        {
            return false;
        }

        if (destination != nullptr)
        {
            memcpy(destination->labels.at(index).at(j).data(), text, length);
            destination->labels.at(index).at(j).at(length) = 0;
        }
    }

    const auto company = save_io::decode<roster_file::CompanyRecord>(*reader);

    if (!company || (company->detachmentSlotMask > regiment_record::detachmentSlotMask) ||
        (std::popcount(company->detachmentSlotMask) != company->detachments))
    {
        return false;
    }

    if (destination != nullptr)
    {
        destination->cursor.at(index) = company->currentDetachmentSlot;
        destination->nextSerial.at(index) = company->nextSerial;
        auto * const tail = std::ranges::copy(company->companyCommander, destination->companyCommanders.at(index).begin()).out;
        std::ranges::copy(company->companyCommanderTail, tail);
    }

    for (int j = 0; j < 4; j++)
    {
        if (((company->detachmentSlotMask & binary::bit(j)) != 0U) &&
            !readDetachment(reader, destination, index, j, army, catalogue))
        {
            return false;
        }
    }

    return true;
}

bool readDetachment(Reader * reader, Regiment * destination, int i, int j, const uint8_t * army, const Catalogue * catalogue)
{
    const size_t offset = static_cast<size_t>(reader->p - army);
    const auto record = save_io::decode<roster_file::DetachmentRecord>(*reader);

    if (!record)
    {
        return false;
    }

    const DetachmentCard * card = findDetachmentCard(catalogue, record->card);
    const auto [high, middle, low] = record->live;
    const unsigned live = (unsigned{high} << binary::wordBits) | (unsigned{middle} << binary::byteBits) | low;

    if ((card == nullptr) || (std::popcount(live) != record->strength) ||
        ((live & (binary::bit(regiment_record::liveBits - card->count) - 1)) != 0U))
    {
        return false;
    }

    if (destination != nullptr)
    {
        const int index = destination->detachmentCount++;
        destination->keys.at(index) = card->key;
        destination->company.at(index) = i;
        destination->detachmentSlots.at(index) = j + 1;
        destination->strength.at(index) = record->strength;
        destination->live.at(index) = live;
        destination->experience.at(index) = record->experience;
        destination->serial.at(index) = record->serial;
        destination->tail.at(index) = record->home;
        destination->detachmentRecordOffset.at(index) = offset;
        std::ranges::copy(record->name, destination->detachmentCommanders.at(index).begin());
        destination->detachmentCommanders.at(index).at(record_size::titleBytes) = 0;
    }

    return true;
}

namespace
{

bool region(Reader * reader, Region * item, Random * random, const Catalogue * catalogue)
{
    const auto record = save_io::decode<roster_file::RegionRecord>(*reader);

    if (!record)
    {
        return false;
    }

    std::ranges::copy(record->label, item->label.begin());
    std::ranges::copy(record->text, item->text.begin());
    std::ranges::copy(record->map, item->map.begin());
    item->income = record->income;
    item->x = record->x;
    item->y = record->y;
    item->neighbours = record->neighbours;
    item->scenario = record->scenario;
    const unsigned present = byte(reader);
    const auto rewardRegiment = reader->remaining();

    if ((present > 1) || ((present != 0U) && !readRegiment(reader, nullptr, catalogue)))
    {
        return false;
    }

    if (present != 0U)
    {
        item->rewardRegiment.assign_range(rewardRegiment.first(rewardRegiment.size() - reader->left));
    }

    item->rewardCount = dword(reader);

    if (item->rewardCount > item->rewards.size())
    {
        return false;
    }

    for (uint32_t i = 0; i < item->rewardCount; i++)
    {
        item->rewards.at(i) = dword(reader);
    }

    if (reader->failed)
    {
        return false;
    }

    const int packed = byte(reader);
    item->stacked = binary::masked(packed, regiment_record::stacked) != 0;
    item->enemies = binary::masked(packed, regiment_record::countMask);

    if (item->enemies != 0U)
    {
        item->chosen = drawAt(random, "load_region:1") % item->enemies;
    }

    auto start = reader->remaining();
    bool mobile = false;

    for (int i = 0; std::cmp_less(i, item->enemies); i++)
    {
        const auto army = reader->remaining();

        if (!readRegiment(reader, std::cmp_equal(i, item->chosen) ? &item->enemy : nullptr, catalogue))
        {
            return false;
        }

        if (!item->stacked && std::cmp_not_equal(i, item->chosen))
        {
            continue;
        }

        if (!item->stacked)
        {
            start = army;
        }

        item->garrisonData.assign_range(start.first(start.size() - reader->left));
        mobile |= binary::masked(storage::at(army, regiment_record::actions), regiment_record::mobile) != 0;
        item->garrisonCount++;
    }

    if (mobile)
    {
        item->garrisonCount |= regiment_record::stacked;
    }

    item->scenes = dword(reader);
    item->objectiveCount = dword(reader);

    if (item->objectiveCount > item->objectives.size())
    {
        return false;
    }

    for (uint32_t i = 0; i < item->objectiveCount; i++)
    {
        item->objectives.at(i).front() = dword(reader);
        item->objectives.at(i).at(1) = dword(reader);
    }

    item->mapObjectives = item->objectives;
    return !reader->failed;
}

} // namespace

bool readRegions(Reader * reader,
                 std::array<Region, map_limits::regionCount> & regions,
                 Random * random,
                 const Catalogue * catalogue)
{
    constexpr unsigned regionVersion = 0x410;
    bool ok = dword(reader) == regionVersion;

    for (int i = 0; ok && (i < map_limits::regionCount); i++)
    {
        regions.at(i) = Region{};
        ok = region(reader, &regions.at(i), random, catalogue);
    }

    return ok;
}

/* Scan each distance layer in region order. Slot zero was preloaded before the loop, so
   the last of the eight links is unused. */
int regionHop(const Session * session, int origin, int goal)
{
    // The last three slots in the region table are outside the movement graph.
    constexpr int regionCount = 37;
    constexpr int usableLinks = 7;
    const auto isRegion = [](int index) { return (index >= 0) && (index < regionCount); };

    if (!isRegion(origin) || !isRegion(goal) || (goal == origin))
    {
        return -1;
    }

    std::array<int, regionCount> distance{};
    std::array<int, regionCount> parent{};
    distance.fill(regionCount);
    distance.at(origin) = 0;

    for (int depth = 0; (depth < regionCount) && (distance.at(goal) == regionCount); depth++)
    {
        for (int i = 0; i < regionCount; i++)
        {
            if (distance.at(i) != depth)
            {
                continue;
            }

            for (int j = 0; j < usableLinks; j++)
            {
                const int next = binary::signExtend(session->regions.at(i).neighbours.at(j));

                if (!isRegion(next))
                {
                    break;
                }

                if (distance.at(next) != regionCount)
                {
                    continue;
                }

                distance.at(next) = depth + 1;
                parent.at(next) = i;
            }
        }
    }

    if (distance.at(goal) == regionCount)
    {
        return -1;
    }

    while (parent.at(goal) != origin)
    {
        goal = parent.at(goal);
    }

    return goal;
}
