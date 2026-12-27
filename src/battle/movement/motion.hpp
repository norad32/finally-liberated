#pragma once

#include "fl/runtime.hpp"

struct BattleGame;
struct Battlefield;
struct Unit;
struct UnitView;

void startWalk(Battlefield & battlefield, Unit & unit, CosmeticRandom random, bool second, int bank);
// Call after each order to fire, with the heading from before. A squad takes new places with every step of its turn.
void turnSquadToFire(BattleGame & game, int priorHeading);
bool walkTick(Unit & unit, UnitView & unitView, int elapsed);
