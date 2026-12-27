#pragma once

struct Game;
struct Projectile;

namespace combat
{

void redirectShot(Game & game, Projectile * projectile);

// Resolve an arrival immediately. Only a repeating barrage starts another flight.
[[nodiscard]] bool resolveProjectile(Game & game, Projectile & shot);

} // namespace combat
