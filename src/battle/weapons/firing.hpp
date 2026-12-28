#pragma once

struct BattleGame;
struct Position;
struct Unit;

bool fireBank(BattleGame & game, Unit & attacker, Unit & target, int bank, bool isSnapFire);
bool fireSelected(BattleGame & game, const char * site);
bool fireAtLocation(BattleGame & game, Position tile);
bool snapFire(BattleGame & game, Unit & target);
