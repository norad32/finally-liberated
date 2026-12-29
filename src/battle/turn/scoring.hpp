#pragma once

#include <array>

struct BattleGame;
struct Battlefield;

void scoreObjectives(Battlefield & battlefield, std::array<int, 2> & scores);

bool scorePhase(BattleGame & game);
