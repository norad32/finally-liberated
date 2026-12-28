#include "battle/weapons/recoil.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <cstddef>

void combat::finishLaunch(Unit & unit)
{
    constexpr unsigned spentLauncher = unit_flag::noOrders | unit_flag::embarked;
    constexpr unsigned missileSlot = binary::bit(3);
    constexpr unsigned missileChannel = binary::bit(4);

    if ((unit.flags & unit_flag::thirdBankUsed) == 0U)
    {
        return;
    }

    unit.flags &= ~unit_flag::thirdBankUsed;

    if (unit.unitType->unitClass() == UnitClass::Vehicle)
    {
        // It stays linked for later saves but no longer occupies a tile.
        unit.flags |= spentLauncher;
    }
    else if (unit.unitType->key == unit_key::warlord)
    {
        unit.disabledSlots |= missileSlot;
        unit.markedSlots |= missileSlot;
        unit.damagedChannels |= missileChannel;
    }
}

void combat::tickRecoil(Unit & unit, int elapsed)
{
    unit.recoilPending = false;

    if (unit.recoil == 0)
    {
        return;
    }

    unit.recoilTime -= elapsed;

    if (unit.recoilTime <= 0)
    {
        finishLaunch(unit);
        unit.recoil = unit.recoilTime = 0;
    }
}

namespace
{

const UnitTiming::Directions & recoilTimes(const Unit & unit, size_t bank)
{
    const UnitTiming & timing = *unit.timing;
    const bool dugIn = unit.dugIn && (bank < timing.dugInRecoil.size()) && (timing.dugInRecoil.at(bank).front().count != 0);
    return dugIn ? timing.dugInRecoil.at(bank) : timing.recoil.at(bank);
}

void startPose(Unit & unit, UnitView & unitView, const UnitTiming::Directions & directions, int pose)
{
    const auto & times = directions.at(board::heading(unit.position.facing));

    if (times.count == 0)
    {
        return;
    }

    unit.recoilTime = times.total();

    if (unit.recoilTime <= 0)
    {
        return;
    }

    unit.recoilPending = true;
    unit.recoil = pose;

    if (!unit.isSquad())
    {
        unitView.poseDelay.at(board::leader) = -unit.recoilTime;
    }
    else
    {
        for (int i = 0; i < board::squadMembers; i++)
        {
            unitView.poseDelay.at(i) = -unit.recoilTime - (times.count * unit.memberDelays.at(i));
        }

        unit.recoilTime += times.count * unit.memberDelays.at(board::leader);
    }
}

} // namespace

void combat::startRecoil(Unit & unit, UnitView & unitView, int bank)
{
    constexpr int recoilBit = 5;

    if (bank < 3)
    {
        startPose(unit, unitView, recoilTimes(unit, bank), static_cast<int>(binary::bit(recoilBit + bank)));
    }
}

void combat::startCharge(Unit & unit, UnitView & unitView)
{
    startPose(unit, unitView, unit.timing->charge, board::charge);
}
