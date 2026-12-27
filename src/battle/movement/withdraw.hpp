#pragma once

struct BattleGame;
struct MatchState;
struct Position;

Position boundaryCell(const MatchState * s, Position goal);
void withdrawUnits(BattleGame * g);
