#pragma once

struct Session;
struct Reader;
struct Region;

namespace save_io
{

struct Writer;

void writeObjectives(Writer & writer, const Session & session, const Region & region);
[[nodiscard]] bool readObjectives(Reader & reader, Session & session, Region & region, bool quick);

} // namespace save_io
