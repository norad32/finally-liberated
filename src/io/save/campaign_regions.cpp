#include "io/save/campaign_regions.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>

namespace save_io
{

namespace
{

namespace reg = regiment_record;

constexpr int strategicMapWidth = 1226;
constexpr int strategicMapHeight = 714;
constexpr int mapExtent = 128;

constexpr int regionVersion = 0x410;

// The second regiment of a region is on its way. It fights before the first one and uses the same deployment places.
bool splitMobile(Region & region, const Catalog & catalog)
{
    Reader raw = readerOf(region.retained);
    Regiment resident{};

    if (!readRegiment(&raw, &resident, &catalog) || (raw.left < reg::bytes))
    {
        return false;
    }

    region.mobile.assign_range(raw.remaining());
    region.retained.resize(region.retained.size() - region.mobile.size());
    raw = readerOf(region.mobile);
    region.mobileKind = storage::at(raw.remaining(), reg::actions);
    Regiment mobile{};

    if (!readRegiment(&raw, &mobile, &catalog) || (raw.left != 0U) || (mobile.detachmentCount == 0))
    {
        return false;
    }

    region.mobileCardKey = mobile.keys.at(mobile.detachmentCount - 1);
    region.enemy = resident;
    return true;
}

// Only what the Strategic Map and the battles need to stay within their bounds.
bool isUsable(const Region & region, int index)
{
    const auto isOutside = [](int value, int limit) { return (value < 0) || (value >= limit); };
    const std::string_view map{region.map.data()};
    const auto objectives = std::span{region.objectives}.first(region.objectiveCount);

    return ((index >= slot_rules::regionLimit) ||
            (!isOutside(region.x, strategicMapWidth) && !isOutside(region.y, strategicMapHeight))) &&
           (map.find_first_of("/\\:") == std::string_view::npos) && !map.contains("..") &&
           std::ranges::none_of(objectives, [](const auto & place) { return std::ranges::max(place) >= mapExtent; }) &&
           std::ranges::all_of(region.neighbors, [](int next) { return (next >= -1) && (next < map_limits::regionCount); });
}

roster_file::RegionRecord recordOf(const Region & region)
{
    roster_file::RegionRecord record;
    std::copy_n(region.label.begin(), record.label.size(), record.label.begin());
    std::copy_n(region.text.begin(), record.text.size(), record.text.begin());
    std::copy_n(region.map.begin(), record.map.size(), record.map.begin());
    record.income = region.income;
    record.x = region.x;
    record.y = region.y;
    record.neighbors = region.neighbors;
    record.scenario = region.scenario;
    return record;
}

void writeRegiment(Writer & writer, std::span<const uint8_t> bytes, const auto & change)
{
    Reader reader = readerOf(bytes);
    auto record = decode<roster_file::RegimentRecord>(reader);

    if (!record)
    {
        writer.failed = true;
        return;
    }

    change(*record);
    write(writer, *record);
    append(&writer, reader.p, record->companies != 0U ? reader.left : 0);
}

void writeEnemies(Writer & writer, const Region & region, int index)
{
    put8(&writer, region.retainedCount);

    if (region.residentDefeated)
    {
        // A defeated regiment keeps its deployment places but loses its companies.
        writeRegiment(writer, region.retained, [](auto & record) { record.companies = record.companyMask = 0; });
    }
    else
    {
        append(&writer, region.retained.data(), region.retained.size());
    }

    if (region.mobile.empty())
    {
        return;
    }

    Reader resident = readerOf(region.retained);
    const auto places = decode<roster_file::RegimentRecord>(resident);

    if (!places)
    {
        writer.failed = true;
        return;
    }

    writeRegiment(writer,
                  region.mobile,
                  [&](auto & record)
                  {
                      record.region = index;
                      record.actions = region.mobileKind;
                      record.places = places->places;
                  });
}

} // namespace

void writeCampaignRegions(Writer & writer, const Session & session)
{
    put32(&writer, regionVersion);

    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region & region = session.regions.at(i);
        write(writer, recordOf(region));
        put8(&writer, static_cast<uint8_t>(!region.garrison.empty()));
        append(&writer, region.garrison.data(), region.garrison.size());
        put32(&writer, region.rewardCount);

        for (const uint32_t reward : std::span{region.rewards}.first(region.rewardCount))
        {
            put32(&writer, reward);
        }

        writeEnemies(writer, region, i);
        put32(&writer, region.scenes);
        put32(&writer, region.objectiveCount);

        for (const auto & [x, y] : std::span{region.mapObjectives}.first(region.objectiveCount))
        {
            put32(&writer, x);
            put32(&writer, y);
        }
    }
}

bool readCampaignRegions(SaveReader & reader, Session & session, Random & rng, const Catalog & catalog)
{
    if (!readRegions(&reader, session.regions, &rng, &catalog))
    {
        return false;
    }

    session.regionCount = map_limits::regionCount;

    for (int i = 0; i < session.regionCount; i++)
    {
        const Place place{reader, "region", i};
        Region & region = session.regions.at(i);

        if (!isUsable(region, i) || (region.enemies > 2U) || (region.stacked && !splitMobile(region, catalog)))
        {
            return reader.reject(LoadFailure::Damaged, "its map, links or regiments don't fit");
        }
    }

    return true;
}

} // namespace save_io
