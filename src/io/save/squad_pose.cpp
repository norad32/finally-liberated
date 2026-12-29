#include "io/save/squad_pose.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/save/battle_file.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace save_io
{

namespace
{

// The squad leader is always counted. Each other squad member occupies a full nibble.
constexpr std::array squadMemberMasks{0x000fU, 0x00f0U, 0x0f00U, 0xf000U};

} // namespace

battle_file::SquadRecord captureSquadPose(const Unit & unit)
{
    battle_file::SquadRecord record;
    std::ranges::transform(
        unit.memberOffsets, record.memberOffsetsX.begin(), [](const auto & offset) { return offset.front(); });
    record.duplicateMemberOffsetsX = record.memberOffsetsX;
    record.x = unit.squadX;
    record.y = unit.squadY;
    record.live = 1;

    for (size_t i = 0; i < squadMemberMasks.size(); i++)
    {
        if (unit.isAlive(i))
        {
            record.live++;
            record.squadMembers |= squadMemberMasks.at(i);
        }
    }

    record.secondHalf = unit.secondHalf;
    record.pose = unit.squadPose;
    record.flags = unit.squadFlags;
    record.transport = unit.transportId ? std::to_underlying(*unit.transportId) + 1 : 0;
    record.initialTransportMovementPoints = unit.initialTransportMovementPoints;
    return record;
}

void restoreSquadPose(LoadLog & log, const battle_file::SquadRecord & record, Unit & unit, int size)
{
    if ((size == 2) && (unit.entrenching || unit.entrenched))
    {
        log.repair("a pair of squad members was entrenched");
        unit.entrenching = unit.entrenched = false;
    }

    if (record.memberOffsetsX != record.duplicateMemberOffsetsX)
    {
        log.repair("the two copies of the squad member positions differ");
    }

    for (size_t i = 0; i < unit.memberOffsets.size(); i++)
    {
        unit.memberOffsets.at(i).front() = record.memberOffsetsX.at(i);
    }

    unit.squadX = record.x;
    unit.squadY = record.y;
    unit.secondHalf = record.secondHalf;
    unit.squadPose = record.pose;
    unit.squadFlags = record.flags;
    unit.initialTransportMovementPoints = record.initialTransportMovementPoints;

    if ((record.transport != 0U) != ((unit.flags & unit_flag::embarked) != 0U))
    {
        log.repair("transport {} doesn't carry the squad", record.transport);
        unit.flags &= ~unit_flag::embarked;
    }
    else if (record.transport != 0U)
    {
        unit.transportId = UnitId{record.transport - 1};
    }

    int live = 1;

    // Keep the freshly rolled sprites for survivors. Mounted pairs use only
    // the first nibble despite having the same on-disk layout as infantry.
    for (size_t i = 0; i < squadMemberMasks.size(); i++)
    {
        const bool alive = ((record.squadMembers & squadMemberMasks.at(i)) != 0U) && std::cmp_less(i, size - 1);
        unit.squadMemberDelays.at(i) = alive ? unit.squadMemberDelays.at(i) : 0;
        live += static_cast<int>(alive);
    }

    log.replace("squad members", record.live, live);
}

} // namespace save_io
