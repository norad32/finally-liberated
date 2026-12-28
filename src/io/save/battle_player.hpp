#pragma once

struct Game;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

void writePlayers(Writer & writer, const Session & session);
[[nodiscard]] bool readPlayers(SaveReader & reader, Game & game);

} // namespace save_io
