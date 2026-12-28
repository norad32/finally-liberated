#include "fl/campaign/regions.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace
{

namespace reg = regiment_record;

int population(unsigned mask)
{
    int count = 0;

    while (mask != 0U)
    {
        mask &= mask - 1;
        count++;
    }

    return count;
}

} // namespace

/* The third presence byte, not the cursor, selects the sparse children.
   Validate even skipped armies: they share the same variable-length stream. */
bool readRegiment(Reader * reader, Regiment * dest, const Catalog * catalog)
{
    const auto army = reader->read(reg::bytes);

    if ((!army) || (storage::at(*army, reg::presence) > reg::slotMask) ||
        (population(storage::at(*army, reg::presence)) != storage::at(*army, reg::count)))
    {
        return false;
    }

    if (dest != nullptr)
    {
        dest->detachmentCount = 0;
        dest->companies = storage::at(*army, reg::count);
        Reader grid = {.p = army->subspan(reg::grid).data(), .left = reg::gridBytes, .failed = false};

        for (int i = 0; i < board::detachmentSlots; i++)
        {
            for (int j = 0; j < board::unitsPerCard; j++)
            {
                Position * position = &dest->strips.at(i).at(j);
                position->x = binary::signedDword(&grid);
                position->y = binary::signedDword(&grid);
                position->facing = binary::signedDword(&grid);
                dword(&grid);
            }
        }
    }

    for (int i = 0; i < 4; i++)
    {
        if ((storage::at(*army, reg::presence) & binary::bit(i)) == 0)
        {
            continue;
        }

        if (!readRegionalCompany(reader, dest, i, army->data(), catalog))
        {
            return false;
        }
    }

    return true;
}

bool readRegionalCompany(Reader * reader, Regiment * dest, int index, const uint8_t * army, const Catalog * catalog)
{
    if (dest != nullptr)
    {
        dest->companyOffset.at(index) = static_cast<size_t>(reader->p - army);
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

        if (dest != nullptr)
        {
            memcpy(dest->labels.at(index).at(j).data(), text, length);
            dest->labels.at(index).at(j).at(length) = 0;
        }
    }

    const auto company = reader->read(reg::companyBytes);

    if ((!company) || (storage::at(*company, reg::companyMask) > reg::slotMask) ||
        (population(storage::at(*company, reg::companyMask)) != storage::at(*company, reg::count)))
    {
        return false;
    }

    if (dest != nullptr)
    {
        dest->cursor.at(index) = storage::at(*company, reg::cursor);
        dest->nextSerial.at(index) = storage::at(*company, reg::serial);
        const auto leader = std::span{dest->leaders.at(index)};
        memcpy(leader.data(), company->data(), reg::cursor);
        memcpy(leader.subspan(reg::cursor).data(), company->subspan(reg::leaderTail).data(), reg::leaderTailBytes);
    }

    for (int j = 0; j < 4; j++)
    {
        if (((storage::at(*company, reg::companyMask) & binary::bit(j)) != 0) &&
            !readDetachment(reader, dest, index, j, army, catalog))
        {
            return false;
        }
    }

    return true;
}

bool readDetachment(Reader * reader, Regiment * dest, int i, int j, const uint8_t * army, const Catalog * catalog)
{
    const auto slot = reader->read(reg::detachmentBytes);

    if (!slot)
    {
        return false;
    }

    const DetachmentCard * card =
        findDetachmentCard(catalog,
                           static_cast<int>(storage::at(*slot, reserve_record::keyLow) |
                                            (unsigned{storage::at(*slot, reserve_record::keyHigh)} << binary::byteBits)));
    const unsigned live = (unsigned{storage::at(*slot, reserve_record::high)} << binary::wordBits) |
                          (unsigned{storage::at(*slot, reserve_record::middle)} << binary::byteBits) |
                          storage::at(*slot, reserve_record::low);

    if ((card == nullptr) || (population(live) != storage::at(*slot, reserve_record::strength)) ||
        ((live & (binary::bit(reg::liveBits - card->count) - 1)) != 0U))
    {
        return false;
    }

    if (dest != nullptr)
    {
        const int index = dest->detachmentCount++;
        dest->keys.at(index) = card->key;
        dest->company.at(index) = i;
        dest->slots.at(index) = j + 1;
        dest->strength.at(index) = storage::at(*slot, reserve_record::strength);
        dest->live.at(index) = live;
        dest->experience.at(index) = slot->front();
        dest->serial.at(index) = storage::at(*slot, 1);
        dest->tail.at(index) = storage::at(*slot, reserve_record::region);
        dest->slotOffset.at(index) = static_cast<size_t>(slot->data() - army);
        memcpy(dest->names.at(index).data(), slot->subspan(reserve_record::name).data(), record_size::titleBytes);
        dest->names.at(index).at(record_size::titleBytes) = 0;
    }

    return true;
}

namespace
{

bool region(Reader * reader, Region * item, Random * rng, const Catalog * catalog)
{
    constexpr auto width = record_size::titleBytes;
    const auto names = reader->read((3 * width) + 1);

    if (!names)
    {
        return false;
    }

    memcpy(item->label.data(), names->data(), width);
    item->income = static_cast<int8_t>(storage::at(*names, width));
    memcpy(item->text.data(), names->subspan(width + 1).data(), width);
    memcpy(item->map.data(), names->last(width).data(), width);
    item->x = binary::signedDword(reader);
    item->y = binary::signedDword(reader);

    for (int i = 0; i < board::directions; i++)
    {
        item->neighbors.at(i) = binary::signedByte(reader);
    }

    item->scenario = word(reader);
    const unsigned present = byte(reader);
    const uint8_t * garrison = reader->p;

    if ((present > 1) || ((present != 0U) && !readRegiment(reader, nullptr, catalog)))
    {
        return false;
    }

    if (present != 0U)
    {
        item->garrison = Reader{.p = garrison, .left = static_cast<size_t>(reader->p - garrison), .failed = false};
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

    item->prefix = Reader{.p = names->data(), .left = static_cast<size_t>(reader->p - names->data()), .failed = false};
    const int packed = byte(reader);
    item->stacked = binary::masked(packed, reg::stacked) != 0;
    item->enemies = binary::masked(packed, reg::countMask);

    if (item->enemies != 0U)
    {
        item->chosen = drawAt(rng, "load_region:1") % item->enemies;
    }

    const uint8_t * start = reader->p;
    bool mobile = false;

    for (int i = 0; std::cmp_less(i, item->enemies); i++)
    {
        const uint8_t * army = reader->p;

        if (!readRegiment(reader, std::cmp_equal(i, item->chosen) ? &item->enemy : nullptr, catalog))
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

        item->retained = Reader{.p = start, .left = static_cast<size_t>(reader->p - start), .failed = false};
        mobile |= binary::masked(storage::at(std::span{army, reg::bytes}, reg::actions), reg::mobile) != 0;
        item->retainedCount++;
    }

    if (mobile)
    {
        item->retainedCount |= reg::stacked;
    }

    start = reader->p;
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

    item->suffix = Reader{.p = start, .left = static_cast<size_t>(reader->p - start), .failed = false};
    return !reader->failed;
}

} // namespace

bool readRegions(Reader * reader, std::array<Region, map_limits::regionCount> & regions, Random * rng, const Catalog * catalog)
{
    constexpr unsigned regionVersion = 0x410;
    bool ok = dword(reader) == regionVersion;

    for (int i = 0; ok && (i < map_limits::regionCount); i++)
    {
        regions.at(i) = Region{};
        ok = region(reader, &regions.at(i), rng, catalog);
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
                const int next = binary::signExtend(session->regions.at(i).neighbors.at(j));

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
