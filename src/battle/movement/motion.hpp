#pragma once

struct BattleGame;
struct Unit;

void startWalk(BattleGame & game, Unit & unit, bool second, int slope);
// Call after each order to fire, with the heading from before. A squad takes new places with every step of its rotation.
void rotateSquadToFire(BattleGame & game, int priorHeading);
bool walkTick(const BattleGame & game, Unit & unit, int elapsed);
