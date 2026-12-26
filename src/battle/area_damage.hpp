#pragma once

struct Game;
struct Projectile;
struct Structure;

namespace combat
{

void collapse(Game & game, Structure * structure);
void areaHit(Game & game, const Projectile * projectile);

} // namespace combat
