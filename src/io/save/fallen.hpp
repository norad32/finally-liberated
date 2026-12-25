#pragma once

struct Battle;
struct Reader;
struct Session;

namespace save_io
{

struct Writer;

void writeFallen(Writer * writer, const Battle & battle);
// The final list consumes the rest of the slot and marks wrecks on the staged map.
[[nodiscard]] bool readFallen(Session * session, Reader * reader);

} // namespace save_io
