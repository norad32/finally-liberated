#pragma once

struct BattleGame;
struct Battlefield;
struct Position;

Position boundaryCell(const Battlefield & battlefield, Position goal);
void withdrawUnits(BattleGame & game);
