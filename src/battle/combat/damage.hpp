#pragma once

#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include <optional>

struct BattleGame;
struct Unit;
struct Weapon;

namespace combat
{

// What a hit did, and where.
struct Impact
{
    ImpactResult result{};
    Pixel point;                    // The aim, moved to the armour plate that was hit.
    std::optional<Tile> deflection; // The force field that stopped the shot.

    // The original stores the deflecting tile over the aim, and later reads its column and row as pixels.
    [[nodiscard]] Pixel nextAim() const { return deflection ? Pixel{.x = deflection->column, .y = deflection->row} : point; }
};

// Rolls dice even if the result doesn't matter.
[[nodiscard]] Impact impact(BattleGame & game, const Unit * attacker, Unit * target, const Weapon * weapon, Pixel aim = {});
bool absorbDamage(BattleGame & game, Unit * target, int damage);

} // namespace combat

namespace combat_effects
{

bool shieldHit(BattleGame * game, Unit * unit, const Weapon * weapon, bool apply);

} // namespace combat_effects
