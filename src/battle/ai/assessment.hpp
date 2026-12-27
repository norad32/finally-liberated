#pragma once

#include "fl/battle/search.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <optional>

struct Battlefield;
struct Unit;

// Values of UnitRating::action.
namespace ai_order
{

inline constexpr int hold = 0;
inline constexpr int closeCombat = 1;
inline constexpr int reposition = 2;
inline constexpr int wait = 3;
inline constexpr int fire = 4; // Plus the weapon bank.

} // namespace ai_order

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
