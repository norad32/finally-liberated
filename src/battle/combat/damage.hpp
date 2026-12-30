#pragma once

#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include <optional>

struct BattleGame;
struct Unit;
struct Weapon;

namespace combat
{

struct Impact
{
    ImpactResult result{};
    Pixel point;
    int heightOffset{};
    std::optional<TilePosition> deflection;

    // The original stores the deflecting tile over the aim, and later reads its column and row as pixels.
    [[nodiscard]] Pixel nextAim() const { return deflection ? Pixel{.x = deflection->column, .y = deflection->row} : point; }
};

// Rolls dice even if the result doesn't matter.
[[nodiscard]] Impact impact(BattleGame & game, const Unit * attacker, Unit & target, const Weapon & weapon, Pixel aim = {});
bool absorbDamage(BattleGame & game, Unit & target, int damage);

} // namespace combat

namespace combat
{

bool shieldHit(BattleGame & game, Unit & unit, const Weapon & weapon, bool apply);

} // namespace combat
