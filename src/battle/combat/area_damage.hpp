#pragma once

struct BattleGame;
struct Position;
struct Projectile;
struct Building;

namespace combat
{

void collapse(BattleGame & game, Building * building);
void damageGround(BattleGame & game, Position centre, int power, int radius);
void areaHit(BattleGame & game, const Projectile & projectile);

} // namespace combat
