#pragma once

#include <cstddef>

struct Map;
struct Reader;

namespace save_io
{

struct Writer;

} // namespace save_io

namespace structure_io
{

// MPP maps and battle saves share the same counted records.
inline constexpr size_t recordBytes = 34;

[[nodiscard]] bool read(Reader & reader, Map & map);
void write(save_io::Writer & writer, const Map & map);

} // namespace structure_io
