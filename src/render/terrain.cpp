#include "fl/render/terrain.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>

namespace terrain_art
{

constexpr int pickRows = 8;
constexpr unsigned tileIndex = 127U;
constexpr int roundUp = 7;
constexpr int fogStrength = 31;
constexpr int displayGreenBits = 6;
constexpr int tileShift = 7;
constexpr int cornerMapStrength = 41;
constexpr int sourceGreenBits = 5;
constexpr unsigned deflectorShieldBit = 8U;

} // namespace terrain_art

namespace
{

using Band = std::array<int, 4>;
struct Shape
{
    int x;
    int y;
    int width;
    int dark;
    int start;
    std::array<Band, 3> bands{};

    // Unused trailing bands stay zero so picking and drawing stop at the same row.
    consteval Shape(int left, int top, int span, int shade, int offset, std::initializer_list<Band> rows) :
        x{left}, y{top}, width{span}, dark{shade}, start{offset}
    {
        std::ranges::copy(rows, bands.begin());
    }
};

// Packed tile offsets are in words. Each band describes the change in
// left edge and width per line, line count and grid edge mask.
constexpr std::array<Shape, board::firstFlatTile> shapes = {
    {
        {30, 1, 4, 0, 0, {{-2, 4, 15, 3}, {2, -4, 15, 3}}},
        {0, 0, 32, 1, 1024, {{1, 1, 16, 2}, {1, -3, 15, 2}}},
        {31, -15, 2, 1, 2064, {{-1, 2, 31, 3}, {2, -4, 15, 3}}},
        {30, -15, 3, 0, 3600, {{-2, 3, 15, 3}, {1, 0, 16, 2}, {1, -3, 15, 2}}},
        {32, 0, 32, 1, 5136, {{-2, 1, 16, 1}, {2, -3, 15, 1}}},
        {0, 0, 64, 1, 6176, {{1, -2, 31, 0}}},
        {31, -15, 3, 0, 7232, {{-1, 3, 15, 3}, {-1, 0, 16, 1}, {2, -3, 15, 1}}},
        {30, -15, 4, 0, 8768, {{-2, 4, 15, 3}, {1, -2, 31, 0}}},
        {30, 1, 4, 0, 10304, {{-2, 4, 14, 3}}},
        {0, 0, 32, 1, 10784, {{2, 0, 15, 3}}},
        {31, -15, 2, 0, 11296, {{-1, 2, 30, 3}}},
        {30, -15, 3, 0, 12288, {{-2, 3, 15, 3}, {2, -1, 15, 3}}},
        {32, 0, 32, 1, 13296, {{-2, 0, 15, 3}}},
        {0, 0, 64, 1, 13808, {{2, -4, 15, 3}}},
        {31, -15, 3, 0, 14352, {{-1, 3, 15, 3}, {-1, -1, 15, 3}}},
    },
};

bool hit(int x, int y, int key)
{
    const Shape * shape = &shapes.at(key < board::firstFlatTile ? key : 0);
    int left = shape->x;
    int width = shape->width;
    int lines = y - shape->y;

    for (int band = 0; (band < 3) && (lines > 0); band++)
    {
        const auto & b = shape->bands.at(band);
        const int n = lines < b.at(2) ? lines : b.at(2);
        left += n * b.at(0);
        width += n * b.at(1);
        lines -= n;
    }

    return (lines == 0) && (x >= left) && (x < left + width);
}

} // namespace

namespace
{

bool pickRaisedTile(int px, int py, int left, int top, const Map * map, int * x, int * y, int raised)
{
    for (int row = -1; row < terrain_art::pickRows; row++)
    {
        for (int side = 0; side < 2; side++)
        {
            const int column = left + (px / 32) + side;
            const int dy = (py % 32) + (binary::parity(column) * 16);
            const int line = top + (py / 32) + row + (dy / 32);
            const Tile * tile = mapTile(*map, column, line);

            if ((tile == nullptr) || ((raised != 0) && !tile->road))
            {
                continue;
            }

            const int key =
                (raised == 0) && (map->sets.at(binary::masked(tile->flags, board::setMask)).kind != 0) ? tile->flags >> 7U : 0;
            const int offset = (dy % 32) - (row * 32) + binary::masked(tile->flags, board::elevationMask) +
                               ((raised != 0) ? tile->feature : 0);

            if (hit((px % board::tilePixels) + ((side != 0) ? 0 : board::tilePixels), offset, key))
            {
                *x = column;
                *y = line;
                return true;
            }
        }
    }

    return false;
}

} // namespace

bool pickTile(const Map * map, int left, int top, int zoom, int px, int py, int * x, int * y)
{
    if ((px < 0) || (px >= map->viewWidth()) || (static_cast<unsigned>(py) >= viewport::height))
    {
        return false;
    }

    px = px * board::fullZoom / zoom;
    py = py * board::fullZoom / zoom;

    for (int raised = 1; raised >= 0; raised--)
    {
        if (pickRaisedTile(px, py, left, top, map, x, y, raised))
        {
            return true;
        }
    }

    return false;
}

namespace
{

uint16_t shade(uint16_t colour, unsigned strength, unsigned greenBits)
{
    constexpr unsigned channelMask = 31U;
    constexpr unsigned channelBits = 5;
    constexpr unsigned fullStrength = 45;
    const unsigned red = greenBits + channelBits;
    const auto component = [colour, strength](unsigned shift)
    { return (((unsigned{colour} >> shift) & channelMask) * strength / fullStrength) << shift; };
    return static_cast<uint16_t>(component(red) | component(greenBits) | component(0));
}

struct TileRow
{
    int px;
    int py;
    int phase;
    int width;
    int step;
    int position;
    bool flipX;
    bool dark;
    bool edges;
};

void drawTileRow(Surface * surface, const TileSet * set, const Tile * tile, TileRow row, int viewWidth)
{
    auto [px, py, phase, width, step, position, flipX, dark, edges] = row;

    for (int i = phase; i < width; i += step, px++)
    {
        if ((px < 0) || (px >= viewWidth) || (static_cast<unsigned>(py) >= viewport::height))
        {
            continue;
        }

        int at = i;

        if (edges && !dark && (i + step >= width))
        {
            at = i + step - 1;
        }

        const int index = position + (flipX ? width - 1 - at : at);

        if ((index < 0) || (index >= set->count * board::tileArea))
        {
            continue;
        }

        uint16_t v = set->pixels.at(index);

        if (dark || (edges && ((i == phase) || (i + step >= width))))
        {
            v = binary::masked((v >> 1U), palette::halfMask);
        }

        surface->pixels.at(py).at(px) = tile->outside || (binary::parity(tile->feature) != 0)
                                            ? shade(v, terrain_art::fogStrength, terrain_art::displayGreenBits)
                                            : v;
    }
}

/* Flat banks omit the first 29 diamonds. */
struct TileSource
{
    const Shape * shape;
    bool packed;
    bool flipX;
    bool flipY;
    int position;
};

TileSource tileSource(const TileSet * set, const Tile * tile)
{
    const int code = tile->flags >> 7U;
    const bool packed = (set->kind != 0) && (code < board::firstFlatTile);
    const bool flipY = !packed && (binary::masked(code, 128U) != 0);
    const bool flipX = !packed && (binary::masked(code, 256U) != 0);
    const Shape * shape = &shapes.at(packed ? code : 0);
    const int position =
        packed ? shape->start : (binary::masked(code, terrain_art::tileIndex) + static_cast<int>(flipY)) * board::tileArea;
    return TileSource{
        .shape = shape,
        .packed = packed,
        .flipX = flipX,
        .flipY = flipY,
        .position = position,
    };
}

bool darkTileEdge(const TileSource & source, int band, int line, unsigned grid)
{
    return (band == 0) && (line == 0) && (binary::masked(source.shape->dark, grid) != 0);
}

void drawTile(Surface * surface, const TileSet * set, const Tile * tile, int x, int y, int zoom, unsigned grid, int viewWidth)
{
    const auto source = tileSource(set, tile);
    const Shape * shape = source.shape;
    int position = source.position;
    int dx = shape->x;
    int width = shape->width;
    int height = shape->y;
    const int step = board::fullZoom / zoom;
    int py = y + binary::floorShift((height * zoom) + terrain_art::roundUp, 3);

    for (int band = 0; band < 3; band++)
    {
        const auto & b = shape->bands.at(band);

        if (b.at(2) == 0)
        {
            break;
        }

        for (int line = static_cast<int>(band != 0); line <= b.at(2); line++, height++)
        {
            if (line != 0)
            {
                dx += b.at(0);
                width += b.at(1);
            }

            if (source.flipY)
            {
                position -= width;
            }

            if ((position < 0) || (position + width > set->count * board::tileArea))
            {
                return;
            }

            if ((height % step) == 0)
            {
                const int px = x + binary::floorShift((dx * zoom) + terrain_art::roundUp, 3);
                const int phase = ((px - x) * step) - dx;
                const bool dark = darkTileEdge(source, band, line, grid);
                const bool edges = binary::masked(source.packed ? b.at(3) : 3, grid) != 0;

                drawTileRow(surface,
                            set,
                            tile,
                            TileRow{
                                .px = px,
                                .py = py,
                                .phase = phase,
                                .width = width,
                                .step = step,
                                .position = position,
                                .flipX = source.flipX,
                                .dark = dark,
                                .edges = edges,
                            },
                            viewWidth);

                py++;
            }

            if (!source.flipY)
            {
                position += width;
            }
        }
    }
}

} // namespace

namespace
{

void drawCornerMapColumn(const Map * map, Surface * surface, int x)
{
    for (int y = 0; y < map->height - (2 * map_limits::rowBias); y++)
    {
        const Tile * c = mapTile(*map, x, y);
        const int flags = c->flags;
        uint16_t v = map->sets.at(binary::masked(flags, board::setMask))
                         .colours.at(binary::masked(binary::floorShift(flags, terrain_art::tileShift), terrain_art::tileIndex));

        if (c->outside || (binary::parity(c->feature) != 0))
        {
            v = shade(v, terrain_art::cornerMapStrength, terrain_art::sourceGreenBits);
        }

        const int py = 11 + (y * 2) - binary::parity(x);

        for (int i = 0; i < 4; i++)
        {
            const int px = 488 + (x * 2) + i;

            if ((px >= viewport::mapLeft) && (px < viewport::mapRight) && (py < viewport::mapBottom))
            {
                fill(surface, Rect{.x = px, .y = py, .w = 1, .h = 1}, v);
            }
        }
    }
}

} // namespace

void drawTerrain(Surface * surface, const Map * map, int left, int top, int zoom, bool grid, File font)
{
    if ((zoom != 2) && (zoom != 4) && (zoom != board::fullZoom))
    {
        return;
    }

    const int size = zoom * 4;

    for (int x = left; x < left + (map->viewWidth() / size) + 1; x++)
    {
        const int px = (x - left - 1) * size;
        int py = -binary::parity(x) * size / 2;

        for (int y = top; y < map->height - map_limits::rowBias; y++, py += size)
        {
            const Tile * tile = mapTile(*map, x, y);

            if (tile == nullptr)
            {
                continue;
            }

            const int flags = tile->flags;
            const int raised = py - (binary::masked(flags, 0x70U) * zoom / 8);

            if (raised >= viewport::height + (size / 2) - 1)
            {
                break;
            }

            if (raised == -1)
            {
                continue;
            }

            drawTile(surface,
                     &map->sets.at(binary::masked(flags, board::setMask)),
                     tile,
                     px,
                     raised,
                     zoom,
                     grid ? 3 : 0,
                     map->viewWidth());

            /* Draw the barrage or deflector shield sign into the backing plane before buildings and filters. Its offset is
               independent of zoom. */
            if ((font.size >= 4) && ((board::terrainKind(tile->terrain) == board::barrageTerrain) ||
                                     (binary::masked(tile->feature, terrain_art::deflectorShieldBit) != 0)))
            {
                clippedText(surface,
                            font,
                            "#",
                            px + board::tilePixels - (textWidth(font, "#") / 2),
                            raised + board::elevationStep - (art::fontHeight(font) / 2),
                            palette::red,
                            Rect{.x = 0, .y = 0, .w = map->viewWidth(), .h = viewport::height});
            }
        }
    }

    if (map->fullWidth)
    {
        return;
    }

    for (int x = 0; x < map->width; x++)
    {
        drawCornerMapColumn(map, surface, x);
    }

    const int x = 490 + (left * 2);
    const int y = 10 + (top * 2);
    const int w = 960 / size;
    const int h = 896 / size;
    fill(surface, Rect{.x = x, .y = y, .w = w, .h = 2}, palette::white);
    fill(surface, Rect{.x = x, .y = y + h - 2, .w = w, .h = 2}, palette::white);
    fill(surface, Rect{.x = x, .y = y, .w = 2, .h = h}, palette::white);
    fill(surface, Rect{.x = x + w - 2, .y = y, .w = 2, .h = h}, palette::white);
}
