#pragma once

struct BattleGame;
struct Position;
struct Unit;

bool fireBank(BattleGame & game, Unit & attacker, Unit & target, int bank, bool isSnapFire);
// Both return false if the unit neither fires nor turns to fire.
bool fireSelected(BattleGame & game, const char * site);
bool fireCell(BattleGame & game, Position cell);
bool snapFire(BattleGame & game, Unit & target);
