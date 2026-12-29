#pragma once

#include "fl/io/save/battle_file.hpp"
#include <span>
#include <vector>

struct Map;
struct Reader;

namespace building_io
{

[[nodiscard]] bool read(Reader & reader, Map & map);
[[nodiscard]] bool restore(std::span<const save_io::battle_file::BuildingRecord> records, Map & map);
[[nodiscard]] std::vector<save_io::battle_file::BuildingRecord> capture(const Map & map);

} // namespace building_io
