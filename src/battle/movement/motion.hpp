#pragma once

struct BattleGame;
struct Unit;

void startWalk(BattleGame & game, Unit & unit, bool second, int slope);
// Call after each order to fire, with the facing from before. A squad takes new places with every step of its rotation.
void rotateSquadToFire(BattleGame & game, int priorFacing);
bool walkTick(const BattleGame & game, Unit & unit, int elapsed);
