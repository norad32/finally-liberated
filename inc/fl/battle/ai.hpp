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
