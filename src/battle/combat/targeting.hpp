#pragma once

#include "fl/runtime.hpp"

struct Battlefield;
struct Unit;
struct UnitType;

namespace combat
{

[[nodiscard]] int relativeFacing(const Unit * attacker, const Unit & target);
[[nodiscard]] int protection(const UnitType & unitType, int row, int facing);
[[nodiscard]] int averageArmour(const Unit & attacker, const Unit & target);

} // namespace combat

// Rating a Weirdboy Tower rolls dice, as in the original.
[[nodiscard]] int
targetValue(const Battlefield & battlefield, Dice dice, const Unit & attacker, const Unit & target, int weaponSlotIndex);
void chooseTarget(Battlefield & battlefield, Unit & unit, bool cycle);
