#pragma once

struct Game;
struct Projectile;

namespace combat
{

void redirectShot(Game & game, Projectile * projectile);
[[nodiscard]] bool dropVictim(Game & game, Projectile * projectile, int elapsed);

// Resolve an arrival immediately. Only a repeating barrage starts another flight.
[[nodiscard]] bool resolveProjectile(Game & game, Projectile & shot);

} // namespace combat
