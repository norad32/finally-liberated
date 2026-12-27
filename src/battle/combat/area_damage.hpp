#pragma once

struct BattleGame;
struct Position;
struct Projectile;
struct Structure;

namespace combat
{

void collapse(BattleGame & game, Structure * structure);
// The outer ring takes half the power.
void damageGround(BattleGame & game, Position center, int power, int radius);
void areaHit(BattleGame & game, const Projectile * projectile);

} // namespace combat
