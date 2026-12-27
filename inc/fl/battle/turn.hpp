#pragma once

struct BattleGame;
struct Battlefield;

void aimSelected(BattleGame & game);
void finishRound(BattleGame & game);
void announceTurn(BattleGame & game);
void clearLinesOfSight(Battlefield & battlefield, unsigned sides);

// The viewer's next unit that can still act, or -1. A previous index of -1 starts with the first unit.
[[nodiscard]] int eligibleUnit(const Battlefield & battlefield, int previous, bool shared);
