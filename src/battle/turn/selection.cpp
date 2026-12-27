#include "battle/turn/selection.hpp"
#include "battle/ai/ai.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/turn/turn.hpp"
#include "fl/battle.hpp"
#include "fl/battle/ai.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"

void aimSelected(BattleGame & game)
{
    MatchState & session = game.session;
    Unit & unit = session.units.at(session.selected);
    const bool aimed = unit.target >= 0;
    chooseTarget(&session, &unit, false);

    if (!aimed && (unit.target >= 0))
    {
        game.events(battle_event::TargetFound{.unitIndex = session.selected});
    }
}

void cycleUnit(BattleGame * game, int previous)
{
    MatchState & session = game->session;

    if (air_support::endStrike(*game) && !session.units.at(session.selected).detached)
    {
        return;
    }

    const int next = eligibleUnit(&session, previous, game->shared_turn != 0);

    if ((next < 0) || (next == previous))
    {
        return;
    }

    if (previous >= 0)
    {
        game->events(battle_event::SelectionLeft{});
    }

    Battle & battle = *session.battle;
    session.selected = next;
    battle.no_selection = false;
    battle.marker_time = marker_state::markerDue;
    battle.bank = weapon_bank::selection(session.units.at(next).uses);
    aimSelected(*game);
    game->events(battle_event::UnitSelected{.unitIndex = next});
}
