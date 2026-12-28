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
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace save_io
{

namespace
{

namespace reg = regiment_record;

constexpr int strategicMapWidth = 1226;
constexpr int strategicMapHeight = 714;
constexpr int mapExtent = 128;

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

// The regiments of a region stand one after the other.
bool captureRegiments(std::span<const uint8_t> bytes, std::vector<SavedRegiment> & regiments)
{
    Reader reader = readerOf(bytes);

    while (reader.left != 0U)
    {
        auto regiment = decode<SavedRegiment>(reader);

        if (!regiment)
        {
            return false;
        }

        regiments.push_back(std::move(*regiment));
    }

    return true;
}

bool captureEnemies(const Region & region, int index, SavedRegion & saved)
{
    saved.enemyCount = region.retainedCount;

    if (!captureRegiments(region.retained, saved.enemies))
    {
        return false;
    }

    if (region.residentDefeated && !saved.enemies.empty())
    {
        // A defeated regiment keeps its deployment places but loses its companies.
        SavedRegiment & defeated = saved.enemies.front();
        defeated.regiment.companies = defeated.regiment.companyMask = 0;
        defeated.companies.clear();
    }

    if (region.mobile.empty())
    {
        return true;
    }

    if (saved.enemies.empty() || !captureRegiments(region.mobile, saved.enemies))
    {
        return false;
    }

    auto & mobile = saved.enemies.back().regiment;
    mobile.region = static_cast<uint8_t>(index);
    mobile.actions = region.mobileKind;
    mobile.places = saved.enemies.front().regiment.places;
    return true;
}

} // namespace

std::optional<std::vector<SavedRegion>> captureCampaignRegions(const Session & session)
{
    std::vector<SavedRegion> regions;

    for (int i = 0; i < map_limits::regionCount; i++)
    {
        const Region & region = session.regions.at(i);
        SavedRegion & saved = regions.emplace_back(SavedRegion{.region = recordOf(region)});

        if (!region.garrison.empty())
        {
            Reader reader = readerOf(region.garrison);
            saved.garrison = decode<SavedRegiment>(reader);
        }

        saved.rewards.assign_range(std::span{region.rewards}.first(region.rewardCount));
        saved.scenes = region.scenes;
        saved.objectives.assign_range(std::span{region.mapObjectives}.first(region.objectiveCount));

        if ((!region.garrison.empty() && !saved.garrison) || !captureEnemies(region, i, saved))
        {
            return std::nullopt;
        }
    }

    return regions;
}

bool restoreRegions(const SavedCampaign & saved, Session & session, Random & rng, const Catalog & catalog)
{
    // The campaign's data file starts with the same bytes.
    std::vector<uint8_t> bytes;
    RecordWriter file{bytes};
    file(saved.regionVersion);
    file.repeated(saved.regions, saved.regions.size());
    Reader reader = readerOf(bytes);
    session.regionCount = map_limits::regionCount;
    return readRegions(&reader, session.regions, &rng, &catalog);
}

bool restoreCampaignRegions(LoadLog & log,
                            const SavedCampaign & saved,
                            Session & session,
                            Random & rng,
                            const Catalog & catalog)
{
    if (!restoreRegions(saved, session, rng, catalog))
    {
        return false;
    }

    for (int i = 0; i < session.regionCount; i++)
    {
        const Place place{log, "region", i};
        Region & region = session.regions.at(i);

        if (!isUsable(region, i) || (region.enemies > 2U) || (region.stacked && !splitMobile(region, catalog)))
        {
            return log.reject(LoadFailure::Damaged, "its map, links or regiments don't fit");
        }
    }

    return true;
}

} // namespace save_io
