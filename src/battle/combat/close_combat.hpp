#pragma once

struct BattleGame;
struct Unit;

void startCloseCombat(BattleGame * g, Unit * left);
void advanceCloseCombat(BattleGame * g, int elapsed);
