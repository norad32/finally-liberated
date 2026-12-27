#pragma once

struct BattleGame;
struct Unit;

void transferTick(BattleGame * game, Unit * unit, int elapsed);
