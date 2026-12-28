#pragma once

#include "fl/runtime.hpp"
#include <functional>
#include <optional>

struct Battlefield;
struct Unit;

namespace combat
{

struct TowerPower
{
    int shots{};
    int chance{};
    int strength{};
};

// Orks nearby power a Weirdboy Tower. Empty if it has too much power and explodes.
// Calls charged for each unit nearby, between the dice rolls.
[[nodiscard]] std::optional<TowerPower> towerPower(const Battlefield & battlefield,
                                                   Dice dice,
                                                   const Unit & tower,
                                                   const std::function<void(const Unit &)> & charged = {});

} // namespace combat
