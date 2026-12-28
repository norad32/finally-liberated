#pragma once

struct Battle;
struct BattleGame;
struct Battlefield;
struct Unit;

void repairExtended(BattleGame & game, Unit & unit);
[[nodiscard]] int armMovingBarrages(Battle & battle, int currentPlayer, bool detachmentMode);
bool hasOrders(const Battlefield & battlefield, int armyIndex);

void finishOrders(Battlefield & battlefield, int detachment);

void prepareTurn(BattleGame & game);

bool refreshTurn(BattleGame & game);
