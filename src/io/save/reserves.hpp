#pragma once

struct Catalog;
struct Session;
struct Reader;

namespace save_io
{

struct Writer;

void writeReserves(Writer & writer, const Session & session);
[[nodiscard]] bool readReserves(Reader & reader, Session & session, const Catalog & catalog);

} // namespace save_io
