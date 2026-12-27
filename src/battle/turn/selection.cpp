#include "fl/battle/selection.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/turn/air_support.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include <array>
#include <utility>

namespace air_support
{

bool endStrike(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;

    if (battle.priorSelection < 0)
    {
        return false;
    }

    recall(battlefield);
    battlefield.selected = std::exchange(battle.priorSelection, -1);
    const Unit & unit = battlefield.units.at(battlefield.selected);
    battle.noSelection = unit.detached;

    if (!unit.detached)
    {
        battle.bank = weapon_bank::selection(unit.uses);
        aimSelected(game);
    }

    game.events(battle_event::StrikeEnded{.unitIndex = battlefield.selected});
    return true;
}

} // namespace air_support

void aimSelected(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Unit & unit = battlefield.units.at(battlefield.selected);
    const bool aimed = unit.target >= 0;
    chooseTarget(battlefield, unit, false);

    if (!aimed && (unit.target >= 0))
    {
        game.events(battle_event::TargetFound{.unitIndex = battlefield.selected});
    }
}

void cycleUnit(BattleGame & game, int previous)
{
    Battlefield & battlefield = game.battlefield;

    if (air_support::endStrike(game) && !battlefield.units.at(battlefield.selected).detached)
    {
        return;
    }

    const int next = eligibleUnit(battlefield, previous, game.sharedTurn != 0);

    if ((next < 0) || (next == previous))
    {
        return;
    }

    if (previous >= 0)
    {
        game.events(battle_event::SelectionLeft{});
    }

    Battle & battle = *battlefield.battle;
    battlefield.selected = next;
    battle.noSelection = false;
    battle.markerTime = marker_state::markerDue;
    battle.bank = weapon_bank::selection(battlefield.units.at(next).uses);
    aimSelected(game);
    game.events(battle_event::UnitSelected{.unitIndex = next});
}

/* Cycle in roster order, skipping passengers, parked or spent units. On a restored null
   selection the search starts at the head. */
int eligibleUnit(const Battlefield & battlefield, int previous, bool shared)
{
    int i = previous;

    for (int n = 0; n < battlefield.count; n++)
    {
        i = (i + 1) % battlefield.count;
        const Unit & unit = battlefield.units.at(i);

        if (shared &&
            (((battlefield.armies.at(unit.side).detachmentFlags.at(unit.detachment) & detachment_flag::spent) != 0U) ||
             ((battlefield.actionMode == 1) && (previous >= 0) &&
              (unit.detachment != battlefield.units.at(previous).detachment))))
        {
            continue;
        }

        if ((unit.side == battlefield.viewer) && ((unit.flags & (unit_flag::inactive | unit_flag::noOrders)) == 0U) &&
            ((unit.movement != 0) || (unit.uses != 0)))
        {
            return i;
        }
    }

    return -1;
}
