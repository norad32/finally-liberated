#include "io/save/objectives.hpp"
#include "fl/battle.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/writer.hpp"
#include <cstdint>
#include <utility>

namespace save_io
{

void writeObjectives(Writer & writer, const MatchState & match, const Region & region)
{
    put32(&writer, region.objective_count);

    // Win32 prepends each loaded objective. Only the tactical list reverses;
    // the saved region suffix retains the strategic coordinate order.
    for (int i = static_cast<int>(region.objective_count) - 1; i >= 0; i--)
    {
        put32(&writer, 0);
        put32(&writer, region.objectives.at(i).front());
        put32(&writer, region.objectives.at(i).at(1));
        put32(&writer, match.objective_owner.at(i));
    }
}

bool readObjectives(Reader & reader, MatchState & match, Region & region, bool quick)
{
    const unsigned count = dword(&reader);

    if (quick)
    {
        if (count > map_limits::objectiveSlots)
        {
            return false;
        }

        region.objective_count = count;
    }
    else if (count != region.objective_count)
    {
        return false;
    }

    const bool mustBeUnclaimed = !quick && (match.turn == 0) && (match.round == 1);

    for (unsigned i = 0; i < count; i++)
    {
        if (dword(&reader) != 0U)
        {
            return false;
        }

        const unsigned x = dword(&reader);
        const unsigned y = dword(&reader);
        const unsigned owner = dword(&reader);

        if (std::cmp_greater_equal(x, match.map.width) || std::cmp_greater_equal(y, match.map.height - map_limits::rowBias) ||
            ((owner != UINT32_MAX) && (mustBeUnclaimed || (owner > 1))))
        {
            return false;
        }

        match.objective_owner.at(i) = owner == UINT32_MAX ? -1 : static_cast<int>(owner);
        region.objectives.at(i) = {x, y};
    }

    return !reader.failed;
}

} // namespace save_io
