#include "io/save/selection.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/writer.hpp"
#include <cstdint>
#include <utility>

namespace save_io
{

namespace
{

bool validWithdrawal(const Session & session)
{
    constexpr unsigned withdrawMask = unit_flag::retreating | unit_flag::withdrawing;
    bool ready = false;

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if ((unit.flags & withdrawMask) != withdrawMask)
        {
            continue;
        }

        if ((unit.side != session.turn) || (unit.movement != 0) || (unit.snapFireShots != 0) || (unit.uses != 0))
        {
            return false;
        }

        ready = true;
    }

    return ready;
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

void writeSelection(Writer & writer, const Session & session)
{
    const auto reference = [](const Unit & unit) { return std::to_underlying(unit.id) + 1; };
    const Battle & battle = *session.battle;
    const Unit & selected = session.units.at(session.selected);
    battle_file::SelectionRecord record;
    record.selected = battle.noSelection || selected.detached ? 0 : reference(selected);
    record.laterTarget = battle.laterTarget;
    record.strikeUsed = static_cast<uint32_t>(battle.strikeUsed);
    record.priorSelection = battle.priorSelection < 0 ? 0 : reference(session.units.at(battle.priorSelection));
    write(writer, record);
}

SelectionStatus restoreSelection(Session & session, unsigned selected, Phase phase)
{
    if ((phase == Phase::Withdrawing) && (!validWithdrawal(session) || (selected != 0U)))
    {
        return SelectionStatus::Invalid;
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

bool restoreStrike(Session & session, const battle_file::SelectionRecord & record, SelectionStatus selection)
{
    const unsigned used = record.strikeUsed;
    const unsigned prior = record.priorSelection;

    if ((used > 1U) || ((prior != 0U) && (used == 0U)))
    {
        return false;
    }

    auto & battle = *session.battle;
    battle.laterTarget = record.laterTarget;
    battle.strikeUsed = used != 0U;

    if ((session.flags & session_flag::quickBattle) == 0)
    {
        return !battle.strikeUsed;
    }

    bool hasAircraft = false;

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if (((unit.flags & unit_flag::aircraft) == 0U) || ((unit.unitType->flags & unit_type_flag::strikeCraft) == 0U))
        {
            if ((prior != 0U) && (unit.id == UnitId{prior - 1}) && (unit.side == session.viewer) && !unit.transportId)
            {
                battle.priorSelection = i;
            }

            continue;
        }

        hasAircraft |= unit.side == session.viewer;

        if ((unit.flags & unit_flag::destroyed) != 0U)
        {
            continue;
        }

        if ((selection != SelectionStatus::Selected) || (i != session.selected) || (unit.side != session.viewer) ||
            (prior == 0U))
        {
            return false;
        }

        battle.sortie = &session.units.at(i);
    }

    return (!battle.strikeUsed || hasAircraft) && ((prior != 0U) == (battle.priorSelection >= 0)) &&
           ((prior != 0U) == (battle.sortie != nullptr));
}

} // namespace save_io
