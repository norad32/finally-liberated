#pragma once

struct Game;

namespace battle_announcements
{

void listen(Game & game); // Shows turn cards and results, and writes the autosave.
void writeDueAutosave(Game & game);

} // namespace battle_announcements
