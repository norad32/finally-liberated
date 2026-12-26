#pragma once

struct Game;
struct Unit;
struct Weapon;

namespace combat
{

void kustomVolley(Game & game, Unit * left, Unit * target, const Weapon * weapon);
void liftAttack(Game & game, const Unit * left, Unit * t, const Weapon * weapon, int previous);

} // namespace combat
