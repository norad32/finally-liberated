#pragma once

struct Game;

namespace battle_announcements
{

void listen(Game & game);
void writeDueAutosave(Game & game);

} // namespace battle_announcements
