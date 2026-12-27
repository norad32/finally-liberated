#pragma once

struct Session;
struct Reader;
struct Region;

namespace save_io
{

struct Writer;

void writeObjectives(Writer & writer, const Session & match, const Region & region);
[[nodiscard]] bool readObjectives(Reader & reader, Session & match, Region & region, bool quick);

} // namespace save_io
