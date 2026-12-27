#pragma once

struct Game;
struct Position;
struct Projectile;
struct Structure;

namespace combat
{

void collapse(Game & game, Structure * structure);
// The outer ring takes half the power.
void damageGround(Game & game, Position center, int power, int radius);
void areaHit(Game & game, const Projectile * projectile);

} // namespace combat
