#include "battle/turn/selection.hpp"
#include "battle/ai/ai.hpp"
#include "battle/combat/targeting.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"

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
