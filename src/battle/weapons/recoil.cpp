#include "battle/weapons/recoil.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <cstddef>

void combat::finishLaunch(Unit & unit)
{
    constexpr unsigned expendedLauncher = unit_flag::done | unit_flag::embarked;
    constexpr unsigned missileSlot = binary::bit(3);
    constexpr unsigned missileSystem = binary::bit(4);

    if ((unit.flags & unit_flag::oneShotBankUsed) == 0U)
    {
        return;
    }

    unit.flags &= ~unit_flag::oneShotBankUsed;

    if (unit.unitType->unitClass() == UnitClass::Vehicle)
    {
        unit.flags |= expendedLauncher;
    }
    else if (unit.unitType->key == unit_key::warlord)
    {
        unit.disabledWeaponSlotsAndDrive |= missileSlot;
        unit.markedWeaponSlotsAndDrive |= missileSlot;
        unit.damagedSystems |= missileSystem;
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
    const bool entrenched =
        unit.entrenched && (bank < timing.entrenchedRecoil.size()) && (timing.entrenchedRecoil.at(bank).front().count != 0);
    return entrenched ? timing.entrenchedRecoil.at(bank) : timing.recoil.at(bank);
}

void startPose(const BattleGame & game, Unit & unit, const UnitTiming::Directions & directions, int pose)
{
    const auto & times = directions.at(board::facing(unit.position.facing));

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

    game.events(battle_event::RecoilStarted{
        .unitIndex = game.battlefield.unitIndex(unit),
        .durationMs = unit.recoilTime,
        .frames = times.count,
    });

    if (unit.isSquad())
    {
        unit.recoilTime += times.count * unit.squadMemberDelays.at(board::squadLeader);
    }
}

} // namespace

void combat::startRecoil(const BattleGame & game, Unit & unit, int bank)
{
    constexpr int recoilBit = 5;

    if (bank < weapon_bank::tertiary)
    {
        startPose(game, unit, recoilTimes(unit, bank), static_cast<int>(binary::bit(recoilBit + bank)));
    }
}

void combat::startCharge(const BattleGame & game, Unit & unit)
{
    startPose(game, unit, unit.timing->charge, board::charge);
}
