#pragma once

struct BattleGame;
struct Unit;

void startCloseCombat(BattleGame & game, Unit & attacker);
void advanceCloseCombat(BattleGame & game, int elapsed);
// Applies the result to both units.
void finishCloseCombat(BattleGame & game);
