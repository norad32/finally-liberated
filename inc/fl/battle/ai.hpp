#pragma once

#include "fl/battle/search.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <optional>

struct BattleGame;
struct MatchState;
struct Unit;

// What the computer would do with a unit, and how much that is worth.
struct Assessment
{
    UnitRating rating{};
    int total{}; // Its share in the value of the detachment.
    int target{-1};
    bool holds{}; // Gets no more orders this turn.
    bool weaponsRated{};
    std::optional<uint32_t> laterTarget;
};

// Leaves the battle as it is, except for the marks of a route search. Those are part of the
// original's rules.
[[nodiscard]] Assessment assessUnit(MatchState & session, Dice dice, Unit & unit);

void aiOrder(BattleGame * g);
void seekCover(MatchState * session, Unit * unit);
int routeCost(MatchState * session, Unit * unit, int x, int y, bool closeCombat);
bool aiMove(BattleGame * game, Unit * unit, int x, int y);

namespace air_support
{

Unit * launchAircraft(BattleGame * game);
void recall(MatchState * session);
// Also selects the unit from before the strike. Returns false if there was no strike.
bool endStrike(BattleGame & game);

} // namespace air_support
