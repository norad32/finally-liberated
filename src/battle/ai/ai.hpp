#pragma once

#include "fl/battle/search.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <optional>

struct BattleGame;
struct Battlefield;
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
[[nodiscard]] Assessment assessUnit(Battlefield & battlefield, Dice dice, Unit & unit);
void aiOrder(BattleGame & game);

namespace air_support
{

Unit * launchAircraft(BattleGame & game);
void recall(Battlefield & battlefield);
// Also selects the unit from before the strike. Returns false if there was no strike.
bool endStrike(BattleGame & game);

} // namespace air_support
