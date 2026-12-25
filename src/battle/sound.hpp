#pragma once

#include <cstdint>

struct Game;
struct Unit;
struct Weapon;

namespace battle_sound
{

// A request may consume random draws or change a unit's motion token.
// Complete it at the call site, even when several land in one tick.
void confirm(Game & game);
void selectForDeployment(Game & game, const Unit & unit);
void selectForBattle(Game & game, const Unit & unit);
void startMotion(Game & game, Unit & unit);
void raiseMotion(Game & game, Unit & unit);
void stopMotion(Game & game, Unit & unit);
void fire(Game & game, const Weapon * weapon);
void hitShield(Game & game);
void hitArmour(Game & game);
void blast(Game & game, const Weapon * weapon);
void casualty(Game & game, const Unit & unit);
void crash(Game & game);
void advancePlaylist(Game & game, int32_t elapsed);

} // namespace battle_sound
