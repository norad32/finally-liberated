#pragma once

struct Catalog;
struct MatchState;
struct Reader;

namespace save_io
{

struct Writer;

void writeReserves(Writer & writer, const MatchState & match);
[[nodiscard]] bool readReserves(Reader & reader, MatchState & match, const Catalog & catalog);

} // namespace save_io
