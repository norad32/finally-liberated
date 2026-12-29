#pragma once

#include <cstdint>

struct Game;
struct Unit;

namespace battle_sound
{

// Draw variants at the call site, so that later rolls keep their place in the random stream.
void confirm(Game & game);
void selectForDeployment(Game & game, const Unit & unit);
void selectForBattle(Game & game, const Unit & unit);
void listen(Game & game); // Plays the sound for each battle event.
void raiseMotion(Game & game, const Unit & unit);
void advancePlaylist(Game & game, int32_t elapsed);

} // namespace battle_sound
