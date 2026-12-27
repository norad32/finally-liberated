#pragma once

#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include <array>

struct Battle;
struct BattleGame;
struct MatchState;

void endPlayerTurn(BattleGame * game);
void cycleUnit(BattleGame * g, int previous);
void aimSelected(BattleGame & game);
void advancePlayer(BattleGame * g);
void finishRound(BattleGame * g);
void playerDialog(BattleGame * g);
void scoreObjectives(MatchState * s, std::array<int, 2> & scores);
int checkPlayer(MatchState * s, int side);
void ownerVisibility(MatchState * session, unsigned sides);
void checkSuppression(MatchState & session, Dice dice, int side, int detachment);

namespace combat_effects
{

void repairExtended(BattleGame * game, Unit * unit);
[[nodiscard]] int armFields(Battle & battle, int turn, bool shared);

} // namespace combat_effects
