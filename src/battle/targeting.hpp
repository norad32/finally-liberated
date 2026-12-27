#pragma once

struct MatchState;
struct Unit;
struct UnitType;

namespace combat
{

[[nodiscard]] int separation(const Unit * attacker, const Unit * target);
[[nodiscard]] int relativeHeading(const Unit * attacker, const Unit * target);
[[nodiscard]] int protection(const UnitType * unitType, int row, int heading);
[[nodiscard]] int averageArmour(const Unit * attacker, const Unit * target);

} // namespace combat
