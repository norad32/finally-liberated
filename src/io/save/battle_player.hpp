#pragma once

struct Game;
struct Reader;
struct Session;

namespace save_io
{

struct Writer;

void writePlayers(Writer & writer, const Session & session);
[[nodiscard]] bool readPlayers(Reader & reader, Game & game);

} // namespace save_io
