#pragma once

struct Reader;
struct Structure;

struct FootprintTile
{
    int x;
    int y;
    int height; // In half levels.
    int crossings;
};

// Reads one tile of a building. The caller starts with a copy of Structure::footprint.
[[nodiscard]] FootprintTile nextFootprintTile(const Structure & structure, Reader & reader);
