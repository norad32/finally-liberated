#include "io/save/objectives.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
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

bool restoreObjectives(std::span<const battle_file::ObjectiveRecord> records, Session & session, Region & region, bool quick)
{
    const size_t count = records.size();

    if (quick)
    {
        if (count > map_limits::objectiveSlots)
        {
            return false;
        }

        region.objectiveCount = static_cast<uint32_t>(count);
    }
    else if (count != region.objectiveCount)
    {
        return false;
    }

    for (size_t i = 0; i < count; i++)
    {
        const auto & record = records.subspan(i).front();

        if ((record.unused != 0U) || std::cmp_greater_equal(record.x, session.map.width) ||
            std::cmp_greater_equal(record.y, session.map.height - map_limits::rowBias) || (record.owner < -1) ||
            (record.owner > 1))
        {
            return false;
        }

        session.objectiveOwner.at(i) = record.owner;
        region.objectives.at(i) = {record.x, record.y};
    }

    return true;
}

} // namespace save_io
