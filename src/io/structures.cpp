#include "io/structures.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace structure_io
{

using save_io::battle_file::StructureRecord;

bool read(Reader & reader, Map & map)
{
    std::vector<StructureRecord> records;
    save_io::RecordReader{reader}.counted<uint16_t>(records);
    return !reader.failed && restore(records, map);
}

bool restore(std::span<const StructureRecord> records, Map & map)
{
    map.structures = static_cast<int>(records.size());
    map.objects.allocate(records.size());

    if (!records.empty() && !map.objects)
    {
        return false;
    }

    for (size_t i = 0; i < records.size(); i++)
    {
        const StructureRecord & record = records.subspan(i).front();
        Structure & structure = map.objects.at(i);
        std::ranges::copy(record.name, structure.name.begin());
        structure.x = record.x;
        structure.y = record.y;
        structure.cost = record.cost;
        structure.ruinCost = record.ruinCost;
        structure.damage = record.damage;
        structure.flags = record.flags;
        structure.collapseSet = record.collapseSet;
        structure.collapseAction = record.collapseAction;
        structure.resistance = record.resistance;
    }

    return true;
}

std::vector<StructureRecord> capture(const Map & map)
{
    std::vector<StructureRecord> records;

    // Win32 prepends each structure when restoring the list.
    for (int i = map.structures - 1; i >= 0; i--)
    {
        const Structure & structure = map.objects.at(i);
        StructureRecord & record = records.emplace_back();
        std::copy_n(structure.name.begin(), record.name.size(), record.name.begin());
        record.x = structure.x;
        record.y = structure.y;
        record.cost = structure.cost;
        record.ruinCost = structure.ruinCost;
        record.damage = structure.damage;
        record.flags = structure.flags;
        record.collapseSet = structure.collapseSet;
        record.collapseAction = structure.collapseAction;
        record.resistance = structure.resistance;
    }

    return records;
}

} // namespace structure_io
