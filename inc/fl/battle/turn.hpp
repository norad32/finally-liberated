#pragma once

struct BattleGame;
struct MatchState;

void aimSelected(BattleGame & game);
void finishRound(BattleGame * g);
void playerDialog(BattleGame * g);
void clearLinesOfSight(MatchState * session, unsigned sides);

// The viewer's next unit that can still act, or -1. A previous index of -1 starts with the first unit.
[[nodiscard]] int eligibleUnit(const MatchState * session, int previous, bool shared);
