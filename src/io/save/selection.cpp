#include "io/save/selection.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/aircraft_pose.hpp"
#include "io/save/load_log.hpp"
#include <cstdint>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

// A unit on its retreat has nothing left to do this turn.
void restoreWithdrawal(LoadLog & log, Session & session)
{
    constexpr unsigned withdrawMask = unit_flag::retreating | unit_flag::withdrawing;

    for (Unit & unit : std::span{session.units}.first(session.count))
    {
        if (((unit.flags & withdrawMask) != withdrawMask) || (unit.side != session.turn))
        {
            continue;
        }

        log.replace("movement of a retreating unit", std::exchange(unit.movement, 0), 0);
        log.replace("snap fire of a retreating unit", std::exchange(unit.snapFireShots, 0), 0);
        log.replace("shots of a retreating unit", std::exchange(unit.uses, 0), 0);
    }
}

bool isStrikeAircraft(const Unit & unit)
{
    return ((unit.flags & unit_flag::aircraft) != 0U) && ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U);
}

// The unit that is selected again after the strike. An unknown one is replaced by the first unit of the player.
int unitBeforeStrike(const Session & session, unsigned reference)
{
    int first = -1;

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if (isStrikeAircraft(unit) || (unit.side != session.viewer) || unit.transportId)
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

bool validSelectionSide(const Session & session, Phase phase, int side)
{
    // The AI's outgoing selection can survive into the last zero-point
    // handover. Reviews also allow skipped turns.
    const bool handover = phase == Phase::Handover;
    const bool terminal = (session.review != 0) || ((session.forceCount != 0) && (session.turn != session.viewer) &&
                                                    (session.armies.at(session.turn).points == 0));

    if (handover && terminal)
    {
        return true;
    }

    // At a handover the outgoing army is still selected.
    return (side == session.viewer) || (handover && (side != session.turn));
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
    record.strikeUsed = static_cast<uint32_t>(battle.strikeUsed);
    record.priorSelection = battle.priorSelection < 0 ? 0 : reference(session.units.at(battle.priorSelection));
    return record;
}

SelectionStatus restoreSelection(LoadLog & log, Session & session, unsigned selected, Phase phase)
{
    if (phase == Phase::Withdrawing)
    {
        restoreWithdrawal(log, session);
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

        // The last enemy unit can still be selected at the start of a turn. Then nothing is selected.
        if (unit.transportId || !validSelectionSide(session, phase, unit.side))
        {
            return SelectionStatus::Empty;
        }

        session.selected = i;
        return SelectionStatus::Selected;
    }

    return SelectionStatus::Invalid;
}

SelectionStatus
restoreStrike(LoadLog & log, Session & session, const battle_file::SelectionRecord & record, SelectionStatus selection)
{
    Battle & battle = *session.battle;
    battle.laterTarget = record.laterTarget;

    if ((session.flags & session_flag::quickBattle) == 0)
    {
        log.replace("used air strike", record.strikeUsed, 0);
        return selection;
    }

    battle.strikeUsed = record.strikeUsed != 0U;
    const int prior = unitBeforeStrike(session, record.priorSelection);

    for (int i = 0; i < session.count; i++)
    {
        Unit & unit = session.units.at(i);

        if (!isStrikeAircraft(unit) || ((unit.flags & unit_flag::destroyed) != 0U))
        {
            continue;
        }

        if ((unit.side != session.viewer) || (prior < 0) || (battle.sortie != nullptr))
        {
            log.repair("aircraft {} was in the air without an order", std::to_underlying(unit.id));
            parkAircraft(session, unit);
            continue;
        }

        if ((selection != SelectionStatus::Selected) || (session.selected != i))
        {
            log.repair("aircraft {} was in the air without being selected", std::to_underlying(unit.id));
        }

        session.selected = i;
        selection = SelectionStatus::Selected;
        battle.sortie = &unit;
        battle.priorSelection = prior;
        battle.strikeUsed = true;
        log.replace("unit before the air strike", record.priorSelection, std::to_underlying(session.units.at(prior).id) + 1);
    }

    if ((battle.sortie == nullptr) && (record.priorSelection != 0U))
    {
        log.replace("unit before the air strike", record.priorSelection, 0);
    }

    return selection;
}

} // namespace save_io
