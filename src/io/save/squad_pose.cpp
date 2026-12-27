#include "io/save/squad_pose.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace save_io
{

namespace
{

// The leader is always counted. Each other member occupies a full nibble.
constexpr std::array memberMasks{0x000fU, 0x00f0U, 0x0f00U, 0xf000U};

} // namespace

void writeSquadPose(Writer & writer, const Unit & unit, const UnitView & unitView)
{
    // Version 1090 writes X scatter twice in place of separate X and Y arrays.
    for (int copy = 0; copy < 2; copy++)
    {
        for (const auto & offset : unitView.scatter)
        {
            put8(&writer, offset.front());
        }
    }

    for (const auto x : unit.squad_x)
    {
        put16(&writer, x);
    }

    for (const auto y : unit.squad_y)
    {
        put16(&writer, y);
    }

    int live = 1;
    unsigned mask = 0;

    for (size_t i = 0; i < memberMasks.size(); i++)
    {
        if (unit.isAlive(i))
        {
            live++;
            mask |= memberMasks.at(i);
        }
    }

    put16(&writer, live);
    put16(&writer, unit.second_half);
    put16(&writer, unit.squad_pose);
    put16(&writer, unit.squad_flags);
    put32(&writer, unit.transportId ? std::to_underlying(*unit.transportId) + 1 : 0);
    put16(&writer, unit.transportMovementBudget);
    put16(&writer, mask);
}

bool readSquadPose(Reader & reader, Unit & unit, UnitView & unitView, int size)
{
    if ((size == 2) && (unit.digging || unit.dugIn))
    {
        return false;
    }

    const auto x = reader.read(game_limits::squadMembers);
    const auto duplicate = reader.read(game_limits::squadMembers);

    if (!x || !duplicate || !std::ranges::equal(*x, *duplicate))
    {
        return false;
    }

    for (size_t i = 0; i < unitView.scatter.size(); i++)
    {
        unitView.scatter.at(i).front() = std::bit_cast<int8_t>(storage::at(*duplicate, i));
    }

    for (auto & coordinate : unit.squad_x)
    {
        coordinate = binary::signedWord(&reader);
    }

    for (auto & coordinate : unit.squad_y)
    {
        coordinate = binary::signedWord(&reader);
    }

    int live = word(&reader);
    unit.second_half = binary::signedWord(&reader);
    unit.squad_pose = binary::signedWord(&reader);
    unit.squad_flags = binary::signedWord(&reader);

    if (const auto link = dword(&reader))
    {
        unit.transportId = UnitId{link - 1};
    }

    if (unit.transportId.has_value() != ((unit.flags & unit_flag::embarked) != 0U))
    {
        return false;
    }

    unit.transportMovementBudget = binary::signedWord(&reader);
    const unsigned mask = word(&reader);

    // Keep the freshly rolled sprites for survivors. Mounted pairs use only
    // the first nibble despite having the same on-disk layout as infantry.
    for (size_t i = 0; i < memberMasks.size(); i++)
    {
        const unsigned member = memberMasks.at(i);
        const unsigned bits = mask & member;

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
