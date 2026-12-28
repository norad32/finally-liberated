#pragma once

struct BattleGame;
struct Projectile;

namespace combat
{

[[nodiscard]] bool resolveProjectile(BattleGame & game, Projectile & shot);

} // namespace combat
