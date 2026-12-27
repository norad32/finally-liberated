#pragma once

#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include <optional>

// A unit that may still choose how to act.
inline constexpr unsigned initialOrders = unit_flag::moveOrFire | unit_flag::fireAndMove;
void refreshAllowance(Unit & unit, int round, std::optional<Dice> dice);
