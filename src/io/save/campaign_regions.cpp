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
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace save_io
{

namespace
{

namespace reg = regiment_record;

constexpr int firstRegional = 0x2100;
constexpr int strategicMapWidth = 1226;
constexpr int strategicMapHeight = 714;
constexpr int mapExtent = 128;

constexpr size_t scenarioOffset = 89;
constexpr size_t afterScenario = scenarioOffset + sizeof(uint16_t);
constexpr int regionVersion = 0x410;

// The second regiment of a region is on its way. It fights before the first one and uses the same deployment places.
bool splitMobile(Region & region, const Catalog & catalog)
{
    Reader raw = region.retained;
    Regiment resident{};

    if (!readRegiment(&raw, &resident, &catalog) || (raw.left < reg::bytes))
    {
        return false;
    }

    region.retained.left -= raw.left;
    region.mobile = raw;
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

bool transferredGarrison(const Session & session, const Region & region)
{
    for (int i = 0; (region.garrison.p != nullptr) && (i < session.forceCount); i++)
    {
        if (session.forces.at(i).source.p == region.garrison.p)
        {
            return true;
        }
    }

    return false;
}

void writeRegionPrefix(Writer & writer, const Session & session, const Region & region)
{
    const auto & prefix = region.prefix;
    if (transferredGarrison(session, region))
    {
        // The transferred regiment now appears in the player's force list.
        const size_t start = static_cast<size_t>(region.garrison.p - prefix.p);
        const size_t end = start + region.garrison.left;
        append(&writer, prefix.p, start - 1);
        put8(&writer, 0);
        append(&writer, prefix.remaining().subspan(end).data(), prefix.left - end);
    }
    else if ((region.scenario >= firstRegional) && (prefix.left >= afterScenario))
    {
        append(&writer, prefix.p, scenarioOffset);
        put16(&writer, region.scenario);
        append(&writer, prefix.remaining().subspan(afterScenario).data(), prefix.left - afterScenario);
    }
    else
    {
        section(&writer, prefix);
    }
}

void writeResident(Writer & writer, const Region & region)
{
    put8(&writer, region.retainedCount);

    if (!region.residentDefeated)
    {
        section(&writer, region.retained);
        return;
    }

    // A defeated regiment keeps its deployment grid but loses its companies.
    const auto record = region.retained.remaining();
    append(&writer, record.data(), reg::count);
    put8(&writer, 0);
    append(&writer, record.subspan(reg::count + 1).data(), reg::presence - reg::count - 1);
    put8(&writer, 0);
    append(&writer, record.subspan(reg::presence + 1).data(), reg::bytes - reg::presence - 1);
}

} // namespace

void writeCampaignRegions(Writer & writer, const Session & session)
{
    put32(&writer, regionVersion);

    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region & region = session.regions.at(i);
        writeRegionPrefix(writer, session, region);
        writeResident(writer, region);

        if (region.mobile.p != nullptr)
        {
            if ((region.mobile.left < reg::bytes) || (region.retained.left < reg::bytes))
            {
                writer.failed = true;
                return;
            }

            append(&writer, region.mobile.p, reg::region);
            put8(&writer, i);
            put8(&writer, region.mobileKind);
            append(&writer, region.retained.remaining().subspan(reg::grid).data(), reg::gridBytes);
            append(&writer, region.mobile.remaining().subspan(reg::bytes).data(), region.mobile.left - reg::bytes);
        }

        section(&writer, region.suffix);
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
