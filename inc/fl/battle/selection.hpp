#pragma once

struct BattleGame;
struct Battlefield;

void aimSelected(BattleGame & game);

[[nodiscard]] int eligibleUnit(const Battlefield & battlefield, int previous, bool detachmentMode);

void cycleUnit(BattleGame & game, int previous);

/* After a loss, goes on with the detachment. The search starts behind its first unit, which is only
   chosen if no other unit can act. */
void replaceSelected(BattleGame & game);

namespace air_support
{

bool endAirStrike(BattleGame & game);

} // namespace air_support
