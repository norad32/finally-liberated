#include "io/buildings.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace building_io
{

using save_io::battle_file::BuildingRecord;

bool read(Reader & reader, Map & map)
{
    std::vector<BuildingRecord> records;
    save_io::RecordReader{reader}.counted<uint16_t>(records);
    return !reader.failed && restore(records, map);
}

bool restore(std::span<const BuildingRecord> records, Map & map)
{
    map.objects.allocate(records.size());
    map.buildings = static_cast<int>(map.objects.view().size());

    if (!records.empty() && !map.objects)
    {
        return false;
    }

    for (size_t i = 0; i < records.size(); i++)
    {
        const BuildingRecord & record = records.subspan(i).front();
        Building & building = map.objects.at(i);
        std::ranges::copy(record.name, building.name.begin());
        building.x = record.x;
        building.y = record.y;
        building.cost = record.cost;
        building.ruinCost = record.ruinCost;
        building.damage = record.damage;
        building.flags = record.flags;
        building.collapseSet = record.collapseSet;
        building.collapseAction = record.collapseAction;
        building.resistance = record.resistance;
    }

    return true;
}

std::vector<BuildingRecord> capture(const Map & map)
{
    std::vector<BuildingRecord> records;

    // The save lists buildings in reverse map order.
    for (int i = map.buildings - 1; i >= 0; i--)
    {
        const Building & building = map.objects.at(i);
        BuildingRecord & record = records.emplace_back();
        std::copy_n(building.name.begin(), record.name.size(), record.name.begin());
        record.x = building.x;
        record.y = building.y;
        record.cost = building.cost;
        record.ruinCost = building.ruinCost;
        record.damage = building.damage;
        record.flags = building.flags;
        record.collapseSet = building.collapseSet;
        record.collapseAction = building.collapseAction;
        record.resistance = building.resistance;
    }

    return records;
}

} // namespace building_io
