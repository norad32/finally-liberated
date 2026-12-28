#pragma once

struct Catalog;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

void writeReserves(Writer & writer, const Session & session);
[[nodiscard]] bool readReserves(SaveReader & reader, Session & session, const Catalog & catalog);

} // namespace save_io
