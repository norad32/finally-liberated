#pragma once

#include <array>

struct Battle;
struct BattleGame;
struct MatchState;
struct Unit;

void endPlayerTurn(BattleGame * game);
void advancePlayer(BattleGame * g);
void scoreObjectives(MatchState * s, std::array<int, 2> & scores);
void checkPlayer(MatchState * s, int side);

namespace combat_effects
{

void repairExtended(BattleGame * game, Unit * unit);
[[nodiscard]] int armFields(Battle & battle, int turn, bool shared);

} // namespace combat_effects
