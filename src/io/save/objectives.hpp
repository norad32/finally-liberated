#pragma once

struct MatchState;
struct Reader;
struct Region;

namespace save_io
{

struct Writer;

void writeObjectives(Writer & writer, const MatchState & match, const Region & region);
[[nodiscard]] bool readObjectives(Reader & reader, MatchState & match, Region & region, bool quick);

} // namespace save_io
