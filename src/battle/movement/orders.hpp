#pragma once

#include <cstdint>

struct BattleGame;
struct Position;
struct Unit;

bool aiMove(BattleGame & game, Unit & unit, int x, int y);
void chargeTarget(BattleGame & game, Unit & attacker, const Unit & target);
void startRoutedUnitMove(BattleGame & game, Unit & unit, Position goal);
bool issueOrder(BattleGame & game, int x, int y);
void undoOrder(BattleGame & game);

enum class EntrenchResult : uint8_t
{
    Started,
    Refused,
    WrongGround,
    TooTired,
};

[[nodiscard]] EntrenchResult entrench(const BattleGame & game, Unit & unit);

bool unentrench(const BattleGame & game, Unit & unit);
