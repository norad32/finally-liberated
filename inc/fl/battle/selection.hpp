#pragma once

struct BattleGame;
struct Battlefield;

void aimSelected(BattleGame & game);

// The viewer's next unit that can still act, or -1. A previous index of -1 starts with the first unit.
[[nodiscard]] int eligibleUnit(const Battlefield & battlefield, int previous, bool shared);

void cycleUnit(BattleGame & game, int previous);

/* After a loss, goes on with the detachment. The search starts behind its first unit, which is only
   chosen if no other unit can act. */
void replaceSelected(BattleGame & game);

namespace air_support
{

// Also selects the unit from before the strike. Returns false if there was no strike.
bool endStrike(BattleGame & game);

} // namespace air_support
