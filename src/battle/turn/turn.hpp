#pragma once

#include <array>

struct Battle;
struct BattleGame;
struct Battlefield;
struct Unit;

void endPlayerTurn(BattleGame & game);
void passTurn(BattleGame & game);
void scoreObjectives(Battlefield & battlefield, std::array<int, 2> & scores);
void clearDefeatedArmy(Battlefield & battlefield, int side);

void repairExtended(BattleGame & game, Unit & unit);
[[nodiscard]] int armPulses(Battle & battle, int turn, bool shared);
