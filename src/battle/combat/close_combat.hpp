#pragma once

struct BattleGame;
struct Unit;

void startCloseCombat(BattleGame & game, Unit & attacker);
void advanceCloseCombat(BattleGame & game, int elapsed);
void finishCloseCombat(BattleGame & game);
