#pragma once

#include "fl/runtime.hpp"

struct Assessment;
struct BattleGame;
struct MatchState;
struct Unit;

// Leaves the battle as it is, except for the marks of a route search. Those are part of the
// original's rules.
[[nodiscard]] Assessment assessUnit(MatchState & session, Dice dice, Unit & unit);
void aiOrder(BattleGame * g);

namespace air_support
{

Unit * launchAircraft(BattleGame * game);
void recall(MatchState * session);
// Also selects the unit from before the strike. Returns false if there was no strike.
bool endStrike(BattleGame & game);

} // namespace air_support
