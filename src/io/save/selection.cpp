#include "io/save/selection.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/flyer_pose.hpp"
#include "io/save/load_log.hpp"
#include <cstdint>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

void restoreRoutedUnits(LoadLog & log, Session & session)
{
    constexpr unsigned routMask = unit_flag::routed | unit_flag::routMovePending;

    for (Unit & unit : std::span{session.units}.first(session.count))
    {
        if (((unit.flags & routMask) != routMask) || (unit.armyIndex != session.currentPlayer))
        {
            continue;
        }

        log.replace("movement points of a routed unit", std::exchange(unit.movementPoints, 0), 0);
        log.replace("snap fire of a routed unit", std::exchange(unit.snapFireShots, 0), 0);
        log.replace("shots of a routed unit", std::exchange(unit.shotsRemaining, 0), 0);
    }
}

bool isStrikeFlyer(const Unit & unit)
{
    return ((unit.flags & unit_flag::flyer) != 0U) && ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U);
}

int unitBeforeAirStrike(const Session & session, unsigned reference)
{
    int first = -1;

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if (isStrikeFlyer(unit) || (unit.armyIndex != session.viewer) || unit.transportId)
        {
            continue;
        }

        if ((reference != 0U) && (unit.id == UnitId{reference - 1}))
        {
            return i;
        }

        first = first < 0 ? i : first;
    }

    return first;
}

bool validSelectionArmy(const Session & session, BattleActivity activity, int armyIndex)
{
    // The computer's outgoing selection can survive into the last zero-point
    // handover. Reviews also allow skipped phases.
    const bool handover = activity == BattleActivity::Handover;
    const bool terminal =
        (session.review != 0) || ((session.campaignRegimentCount != 0) && (session.currentPlayer != session.viewer) &&
                                  (session.armies.at(session.currentPlayer).moraleScore == 0));

    if (handover && terminal)
    {
        return true;
    }

    return (armyIndex == session.viewer) || (handover && (armyIndex != session.currentPlayer));
}

} // namespace

battle_file::SelectionRecord captureSelection(const Session & session)
{
    const auto reference = [](const Unit & unit) { return std::to_underlying(unit.id) + 1; };
    const Battle & battle = *session.battle;
    const Unit & selected = session.units.at(session.selected);
    battle_file::SelectionRecord record;
    record.selected = battle.noSelection || selected.detached ? 0 : reference(selected);
    record.laterTarget = battle.laterTarget;
    record.airStrikeUsed = static_cast<uint32_t>(battle.airStrikeUsed);
    record.priorSelection = battle.priorSelection < 0 ? 0 : reference(session.units.at(battle.priorSelection));
    return record;
}

SelectionStatus restoreSelection(LoadLog & log, Session & session, unsigned selected, BattleActivity activity)
{
    if (activity == BattleActivity::MovingRoutedUnits)
    {
        restoreRoutedUnits(log, session);
        return SelectionStatus::Empty;
    }

    if (selected == 0U)
    {
        return SelectionStatus::Empty;
    }

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if (unit.id != UnitId{selected - 1})
        {
            continue;
        }

        // The last enemy unit can still be selected at the start of a phase. Then nothing is selected.
        if (unit.transportId || !validSelectionArmy(session, activity, unit.armyIndex))
        {
            return SelectionStatus::Empty;
        }

        session.selected = i;
        return SelectionStatus::Selected;
    }

    return SelectionStatus::Invalid;
}

SelectionStatus
restoreAirStrike(LoadLog & log, Session & session, const battle_file::SelectionRecord & record, SelectionStatus selection)
{
    Battle & battle = *session.battle;
    battle.laterTarget = record.laterTarget;

    if ((session.flags & session_flag::quickBattle) == 0)
    {
        log.replace("used air strike", record.airStrikeUsed, 0);
        return selection;
    }

    battle.airStrikeUsed = record.airStrikeUsed != 0U;
    const int prior = unitBeforeAirStrike(session, record.priorSelection);

    for (int i = 0; i < session.count; i++)
    {
        Unit & unit = session.units.at(i);

        if (!isStrikeFlyer(unit) || ((unit.flags & unit_flag::destroyed) != 0U))
        {
            continue;
        }

        if ((unit.armyIndex != session.viewer) || (prior < 0) || (battle.airStrikeUnit != nullptr))
        {
            log.repair("flyer {} was in the air without an order", std::to_underlying(unit.id));
            parkFlyer(session, unit);
            continue;
        }

        if ((selection != SelectionStatus::Selected) || (session.selected != i))
        {
            log.repair("flyer {} was in the air without being selected", std::to_underlying(unit.id));
        }

        session.selected = i;
        selection = SelectionStatus::Selected;
        battle.airStrikeUnit = &unit;
        battle.priorSelection = prior;
        battle.airStrikeUsed = true;
        log.replace("unit before the air strike", record.priorSelection, std::to_underlying(session.units.at(prior).id) + 1);
    }

    if ((battle.airStrikeUnit == nullptr) && (record.priorSelection != 0U))
    {
        log.replace("unit before the air strike", record.priorSelection, 0);
    }

    return selection;
}

} // namespace save_io
