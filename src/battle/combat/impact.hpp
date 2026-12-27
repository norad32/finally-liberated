#pragma once

struct BattleGame;
struct Projectile;

namespace combat
{

void redirectShot(BattleGame & game, Projectile & projectile);

// Resolve an arrival immediately. Only a repeating barrage starts another flight.
[[nodiscard]] bool resolveProjectile(BattleGame & game, Projectile & shot);

} // namespace combat
