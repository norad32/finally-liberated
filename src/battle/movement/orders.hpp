#pragma once

#include <cstdint>

struct BattleGame;
struct Position;
struct Unit;

bool aiMove(BattleGame & game, Unit & unit, int x, int y);
void chargeTarget(BattleGame & game, Unit & attacker, const Unit & target);
void startWithdrawal(BattleGame & game, Unit & unit, Position goal);
bool issueOrder(BattleGame & game, int x, int y);
void undoOrder(BattleGame & game);

enum class DigInResult : uint8_t
{
    Started,
    Refused,
    WrongGround, // For example in a city.
    TooTired,
};

[[nodiscard]] DigInResult digIn(const BattleGame & game, Unit & unit);

// Returns false if the unit isn't dug in.
bool leaveCover(const BattleGame & game, Unit & unit);
