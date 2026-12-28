#include "io/save/squad_pose.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace save_io
{

namespace
{

// The leader is always counted. Each other member occupies a full nibble.
constexpr std::array memberMasks{0x000fU, 0x00f0U, 0x0f00U, 0xf000U};

} // namespace

void writeSquadPose(Writer & writer, const Unit & unit)
{
    battle_file::SquadRecord record;
    std::ranges::transform(unit.scatter, record.scatterX.begin(), [](const auto & offset) { return offset.front(); });
    record.scatterX2 = record.scatterX;
    record.x = unit.squadX;
    record.y = unit.squadY;
    record.live = 1;

    for (size_t i = 0; i < memberMasks.size(); i++)
    {
        if (unit.isAlive(i))
        {
            record.live++;
            record.members |= memberMasks.at(i);
        }
    }

    record.secondHalf = unit.secondHalf;
    record.pose = unit.squadPose;
    record.flags = unit.squadFlags;
    record.transport = unit.transportId ? std::to_underlying(*unit.transportId) + 1 : 0;
    record.transportMovementBudget = unit.transportMovementBudget;
    write(writer, record);
}

bool readSquadPose(Reader & reader, Unit & unit, int size)
{
    const auto record = decode<battle_file::SquadRecord>(reader);

    if (!record || ((size == 2) && (unit.digging || unit.dugIn)) || (record->scatterX != record->scatterX2))
    {
        return false;
    }

    for (size_t i = 0; i < unit.scatter.size(); i++)
    {
        unit.scatter.at(i).front() = record->scatterX.at(i);
    }

    unit.squadX = record->x;
    unit.squadY = record->y;
    unit.secondHalf = record->secondHalf;
    unit.squadPose = record->pose;
    unit.squadFlags = record->flags;
    unit.transportMovementBudget = record->transportMovementBudget;

    if (record->transport != 0U)
    {
        unit.transportId = UnitId{record->transport - 1};
    }

    if (unit.transportId.has_value() != ((unit.flags & unit_flag::embarked) != 0U))
    {
        return false;
    }

    int live = record->live;

    // Keep the freshly rolled sprites for survivors. Mounted pairs use only
    // the first nibble despite having the same on-disk layout as infantry.
    for (size_t i = 0; i < memberMasks.size(); i++)
    {
        const unsigned member = memberMasks.at(i);
        const unsigned bits = record->members & member;

        if (bits == 0U)
        {
            unit.memberDelays.at(i) = 0;
        }
        else if ((bits == member) && std::cmp_less(i, size - 1))
        {
            live--;
        }
        else
        {
            return false;
        }
    }

    return live == 1;
}

} // namespace save_io
