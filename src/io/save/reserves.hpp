#pragma once

struct Catalog;
struct Session;
struct Reader;

namespace save_io
{

struct Writer;

void writeReserves(Writer & writer, const Session & match);
[[nodiscard]] bool readReserves(Reader & reader, Session & match, const Catalog & catalog);

} // namespace save_io
