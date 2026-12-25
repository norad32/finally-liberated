#include "io/structures.hpp"
#include "fl/battle.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "io/save/writer.hpp"
#include <cstddef>
#include <cstring>

namespace structure_io
{

// The ninth byte in Structure::name is the in-memory terminator.
constexpr size_t nameBytes = 8;
static_assert(map_limits::structureNameBytes == nameBytes + 1);

bool read(Reader & reader, Map & map)
{
    map.structures = word(&reader);

    if (reader.failed || (static_cast<size_t>(map.structures) > reader.left / recordBytes))
    {
        return false;
    }

    map.objects.allocate(map.structures);

    if ((map.structures != 0) && !map.objects)
    {
        return false;
    }

    for (int i = 0; i < map.structures; i++)
    {
        Structure & structure = map.objects.at(i);
        memcpy(structure.name.data(), take(&reader, nameBytes), nameBytes);
        structure.x = binary::signedWord(&reader);
        structure.y = binary::signedWord(&reader);
        structure.cost = dword(&reader);
        structure.ruin_cost = dword(&reader);
        structure.damage = dword(&reader);
        structure.flags = byte(&reader);
        structure.collapse_set = dword(&reader);
        structure.collapse_action = dword(&reader);
        structure.resistance = byte(&reader);
    }

    return !reader.failed;
}

void write(save_io::Writer & writer, const Map & map)
{
    put16(&writer, map.structures);

    // Win32 prepends each structure when restoring the list.
    for (int i = map.structures - 1; i >= 0; i--)
    {
        const Structure & structure = map.objects.at(i);
        append(&writer, structure.name.data(), nameBytes);
        put16(&writer, structure.x);
        put16(&writer, structure.y);
        put32(&writer, structure.cost);
        put32(&writer, structure.ruin_cost);
        put32(&writer, structure.damage);
        put8(&writer, structure.flags);
        put32(&writer, structure.collapse_set);
        put32(&writer, structure.collapse_action);
        put8(&writer, structure.resistance);
    }
}

} // namespace structure_io
