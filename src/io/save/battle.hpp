#pragma once

struct Game;
struct Reader;
struct Session;

namespace save_io
{

struct Writer;

[[nodiscard]] bool canSaveBattle(const Session & session, int slot);
void writeBattle(Writer & writer, const Session & session);
[[nodiscard]] bool restoreBattle(Reader & reader, Game & game);

} // namespace save_io
