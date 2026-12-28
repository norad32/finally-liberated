#include "io/save/objectives.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/writer.hpp"
#include <utility>

namespace save_io
{

void writeObjectives(Writer & writer, const Session & session, const Region & region)
{
    put32(&writer, region.objectiveCount);

    // Win32 prepends each loaded objective. Only the tactical list reverses;
    // the saved region suffix retains the strategic coordinate order.
    for (int i = static_cast<int>(region.objectiveCount) - 1; i >= 0; i--)
    {
        const auto [x, y] = region.objectives.at(i);
        battle_file::ObjectiveRecord record;
        record.x = x;
        record.y = y;
        record.owner = session.objectiveOwner.at(i);
        write(writer, record);
    }
}

bool readObjectives(Reader & reader, Session & session, Region & region, bool quick)
{
    const unsigned count = dword(&reader);

    if (quick)
    {
        if (count > map_limits::objectiveSlots)
        {
            return false;
        }

        region.objectiveCount = count;
    }
    else if (count != region.objectiveCount)
    {
        return false;
    }

    const bool mustBeUnclaimed = !quick && (session.turn == 0) && (session.round == 1);

    for (unsigned i = 0; i < count; i++)
    {
        const auto record = decode<battle_file::ObjectiveRecord>(reader);

        if (!record || (record->unused != 0U) || std::cmp_greater_equal(record->x, session.map.width) ||
            std::cmp_greater_equal(record->y, session.map.height - map_limits::rowBias) || (record->owner < -1) ||
            (record->owner > (mustBeUnclaimed ? -1 : 1)))
        {
            return false;
        }

        session.objectiveOwner.at(i) = record->owner;
        region.objectives.at(i) = {record->x, record->y};
    }

    return !reader.failed;
}

} // namespace save_io
