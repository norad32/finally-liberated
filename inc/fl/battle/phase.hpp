#pragma once

struct BattleGame;

void finishTurn(BattleGame & game);
void announcePhase(BattleGame & game);

void endPlayerPhase(BattleGame & game);
void passPhase(BattleGame & game);
