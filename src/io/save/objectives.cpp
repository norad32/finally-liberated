#include "io/save/objectives.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/load_log.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace save_io
{

std::vector<battle_file::ObjectiveRecord> captureObjectives(const Session & session, const Region & region)
{
    std::vector<battle_file::ObjectiveRecord> records;

    // Win32 prepends each loaded objective. Only the tactical list reverses;
    // the saved region suffix retains the strategic coordinate order.
    for (int i = static_cast<int>(region.objectiveCount) - 1; i >= 0; i--)
    {
        const auto [x, y] = region.objectives.at(i);
        battle_file::ObjectiveRecord & record = records.emplace_back();
        record.x = x;
        record.y = y;
        record.owner = session.objectiveOwner.at(i);
    }

    return records;
}

bool restoreObjectives(LoadLog & log,
                       std::span<const battle_file::ObjectiveRecord> records,
                       Session & session,
                       Region & region,
                       bool quickBattle)
{
    const size_t count = records.size();

    const auto saved = static_cast<int64_t>(count);

    if (quickBattle ? !log.inRange("number of objectives", saved, 0, map_limits::objectiveSlots)
                    : !log.expect("number of objectives", saved, region.objectiveCount))
    {
        return false;
    }

    region.objectiveCount = static_cast<uint32_t>(count);

    for (size_t i = 0; i < count; i++)
    {
        const auto & record = records.subspan(i).front();
        const Place place{log, "objective", static_cast<int>(i) + 1};

        if (!log.expect("unused value", record.unused, 0) || !log.inRange("column", record.x, 0, session.map.width - 1) ||
            !log.inRange("row", record.y, 0, session.map.height - map_limits::rowBias - 1) ||
            !log.inRange("owner", record.owner, -1, 1))
        {
            return false;
        }

        session.objectiveOwner.at(i) = record.owner;
        region.objectives.at(i) = {record.x, record.y};
    }

    return true;
}

} // namespace save_io
