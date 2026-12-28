#pragma once

struct Battle;
struct BattleGame;
struct Battlefield;
struct Unit;

void repairExtended(BattleGame & game, Unit & unit);
[[nodiscard]] int armPulses(Battle & battle, int turn, bool shared);
bool hasOrders(const Battlefield & battlefield, int armyIndex);

void finishOrders(Battlefield & battlefield, int detachment);

void prepareRound(BattleGame & game);

bool refreshRound(BattleGame & game);
