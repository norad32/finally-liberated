#include "fl/surface.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

/* The high bit of a 555 sprite becomes the low green bit of the 565 surface. */
uint16_t colour565(uint16_t pixel)
{
    constexpr unsigned redGreen = 0x7fe0U;
    constexpr unsigned blue = 31U;
    constexpr unsigned highBit = 0x8000U;
    constexpr unsigned greenShift = 10;
    return static_cast<uint16_t>(((pixel & redGreen) << 1U) | (pixel & blue) | ((pixel & highBit) >> greenShift));
}

namespace
{

constexpr unsigned compressedTga = 10;
constexpr unsigned transparent = 32U;

bool readHeader(Reader & reader, Bitmap * bitmap, bool tga, unsigned & type)
{
    constexpr int imageVersion = 100;
    constexpr size_t tgaOrigins = 9;
    constexpr unsigned orientation = 0x30U;
    constexpr int maxDimension = 4096;
    constexpr int iconSize = 20;
    constexpr int advertisedHeight = 1480;
    constexpr size_t iconBytes = sizeof(uint16_t) * iconSize * (advertisedHeight + iconSize);
    type = 2;

    if (tga)
    {
        const int id = byte(&reader);

        if (byte(&reader) != 0U)
        {
            return false;
        }

        type = byte(&reader);

        if ((type != 2) && (type != compressedTga))
        {
            return false;
        }

        take(&reader, tgaOrigins);
        bitmap->width = word(&reader);
        bitmap->height = word(&reader);

        if ((byte(&reader) != binary::wordBits) || (binary::masked(byte(&reader), orientation) != 0))
        {
            return false;
        }

        take(&reader, id);
    }
    else
    {
        if (dword(&reader) != imageVersion)
        {
            return false;
        }

        bitmap->width = binary::signedDword(&reader);
        bitmap->height = binary::signedDword(&reader);

        /* UNITICON contains 60,000 bytes, one more 20x20 icon than its header height implies. */
        if ((bitmap->width == iconSize) && (bitmap->height == advertisedHeight) && (reader.left == iconBytes))
        {
            bitmap->height += iconSize;
        }
    }

    return !reader.failed && (bitmap->width >= 1) && (bitmap->width <= maxDimension) && (bitmap->height >= 1) &&
           (bitmap->height <= maxDimension);
}

bool decode(Reader reader, Bitmap * bitmap, bool tga)
{
    constexpr unsigned repeated = 128U;
    constexpr unsigned countMask = repeated - 1;
    unsigned type{};

    if (!readHeader(reader, bitmap, tga, type))
    {
        return false;
    }

    const size_t plane = static_cast<size_t>(bitmap->width) * bitmap->height;
    const size_t frames = tga ? 1 : reader.left / (2 * plane);

    if ((frames == 0) || !std::in_range<int>(frames) || (!tga && ((reader.left % (2 * plane)) != 0U)))
    {
        return false;
    }

    bitmap->frames = static_cast<int>(frames);
    const size_t count = plane * frames;

    if (!bitmap->allocate(count))
    {
        return false;
    }

    const std::span pixels{bitmap->pixels, count};

    for (size_t i = 0; i < count;)
    {
        const unsigned packet = type == compressedTga ? byte(&reader) : 0;
        const unsigned length = (packet & countMask) + 1;

        if (length > count - i)
        {
            return false;
        }

        uint16_t v = 0;

        for (unsigned j = 0; j < length; j++, i++)
        {
            if ((j == 0U) || ((packet & repeated) == 0U))
            {
                v = colour565(word(&reader));
            }

            if (reader.failed)
            {
                return false;
            }

            const size_t position =
                tga ? ((bitmap->height - 1 - (i / bitmap->width)) * bitmap->width) + (i % bitmap->width) : i;
            storage::at(pixels, position) = v;
        }
    }

    return true;
}

} // namespace

bool imageLoad(const char * root, const char * name, Bitmap * bitmap, bool tga)
{
    Asset file;

    if (!readAsset(root, name, &file))
    {
        return false;
    }

    Bitmap decoded;

    if (!decode(Reader{.p = file.bytes, .left = file.size, .failed = false}, &decoded, tga))
    {
        return false;
    }

    *bitmap = std::move(decoded);
    return true;
}

void blit(Surface * surface, const Image * image, int frame, int x, int y, bool mask)
{
    if ((frame < 0) || (frame >= image->frames))
    {
        return;
    }

    const size_t plane = static_cast<size_t>(image->width) * image->height;
    const auto pixels = image->view().subspan(plane * frame, plane);

    for (int j = 0; j < image->height; j++)
    {
        if (static_cast<unsigned>(y + j) >= canvas::height)
        {
            continue;
        }

        for (int i = 0; i < image->width; i++)
        {
            if (static_cast<unsigned>(x + i) >= canvas::width)
            {
                continue;
            }

            const uint16_t v = storage::at(pixels, (j * image->width) + i);

            if (!mask || (binary::masked(v, transparent) == 0))
            {
                surface->pixels.at(y + j).at(x + i) = v;
            }
        }
    }
}

void tile(Surface * surface, Rect rect, const Image * image)
{
    for (int j = 0; j < rect.h; j++)
    {
        for (int i = 0; i < rect.w; i++)
        {
            if ((static_cast<unsigned>(rect.y + j) < canvas::height) && (static_cast<unsigned>(rect.x + i) < canvas::width))
            {
                surface->pixels.at(rect.y + j).at(rect.x + i) =
                    storage::at(image->view(), ((j % image->height) * image->width) + (i % image->width));
            }
        }
    }
}

void fill(Surface * surface, Rect rect, uint16_t ink)
{
    for (int j = 0; j < rect.h; j++)
    {
        for (int i = 0; i < rect.w; i++)
        {
            if ((static_cast<unsigned>(rect.y + j) < canvas::height) && (static_cast<unsigned>(rect.x + i) < canvas::width))
            {
                surface->pixels.at(rect.y + j).at(rect.x + i) = colour565(ink);
            }
        }
    }
}

void presentRgb(Surface * surface)
{
    constexpr unsigned redShift = 11;
    constexpr unsigned greenShift = 5;
    constexpr unsigned greenMask = 63;
    constexpr unsigned blueMask = 31;

    for (int y = 0; y < canvas::height; y++)
    {
        for (int x = 0; x < canvas::width; x++)
        {
            const unsigned v = surface->pixels.at(y).at(x);
            const unsigned r = v >> redShift;
            const unsigned g = (v >> greenShift) & greenMask;
            const unsigned b = v & blueMask;
            surface->rgb.at(y).at(x).front() = (r << 3U) | (r >> 2U);
            surface->rgb.at(y).at(x).at(1) = (g << 2U) | (g >> 4U);
            surface->rgb.at(y).at(x).at(2) = (b << 3U) | (b >> 2U);
        }
    }
}

namespace
{

/* Descending character ranges store two-bit coverage without row padding. */
int glyph(Surface * surface, File file, unsigned char code, int x, int y, uint16_t ink, int fade, const Rect * clip)
{
    if (file.size < 4)
    {
        return 0;
    }

    const std::span header{file.bytes, file.size};
    const bool shaded = header.front() > storage::at(header, 1);
    const unsigned low = storage::at(header, static_cast<size_t>(shaded));
    const unsigned high = storage::at(header, static_cast<size_t>(!shaded));

    if ((code < low) || (code > high))
    {
        return 0;
    }

    Reader table = {.p = header.subspan(4).data(), .left = file.size - 4, .failed = false};
    Reader reader = table;
    take(&table, sizeof(uint16_t) * (code - low));
    const size_t offset = word(&table);

    if (table.failed)
    {
        return 0;
    }

    take(&reader, offset);
    constexpr unsigned spacingMask = 7U;
    constexpr unsigned startMask = 15U;
    const unsigned packed = byte(&reader);
    const int width = static_cast<int>(packed >> 3U);
    const unsigned metrics = byte(&reader);
    const int start = static_cast<int>(metrics & startMask);
    const int end = storage::at(header, 3) - static_cast<int>(metrics >> 4U);
    const unsigned bits = shaded ? 2 : 1;
    const int advance = width + static_cast<int>(packed & spacingMask);

    if (reader.failed)
    {
        return 0;
    }

    /* The space glyph has an empty vertical interval but still advances. */
    if (end <= start)
    {
        return advance;
    }

    if (reader.left * binary::byteBits < static_cast<size_t>(end - start) * width * bits)
    {
        return 0;
    }

    if (surface == nullptr)
    {
        return advance;
    }

    const uint16_t dim = palette::half(ink);
    std::array<uint16_t, 4> colours = {{0, ink, static_cast<uint16_t>(dim + palette::half(dim)), dim}};

    for (int k = 0; k < fade; k++)
    {
        for (int i = 1; i < 4; i++)
        {
            colours.at(i) = palette::half(colours.at(i));
        }
    }

    const std::span coverage{reader.p, reader.left};
    unsigned bit = 0;

    for (int j = start; j < end; j++)
    {
        for (int i = 0; i < width; i++, bit += bits)
        {
            const unsigned value = storage::at(coverage, bit / binary::byteBits);
            const unsigned shift = binary::byteBits - bits - (bit % binary::byteBits);
            const unsigned level = (value >> shift) & ((1U << bits) - 1U);

            if ((clip != nullptr) &&
                ((x + i < clip->x) || (y + j < clip->y) || (x + i >= clip->x + clip->w) || (y + j >= clip->y + clip->h)))
            {
                continue;
            }

            if ((level != 0) && (static_cast<unsigned>(y + j) < canvas::height) &&
                (static_cast<unsigned>(x + i) < canvas::width))
            {
                surface->pixels.at(y + j).at(x + i) = colours.at(level);
            }
        }
    }

    return advance;
}

} // namespace

int textWidth(File font, const char * text)
{
    int width = 0;

    for (const unsigned char code : std::string_view{text})
    {
        width += glyph(nullptr, font, code, 0, 0, 0, 0, nullptr);
    }

    return width;
}

void paintText(Surface * surface, File font, const char * text, int x, int y, uint16_t ink)
{
    for (const unsigned char code : std::string_view{text})
    {
        x += glyph(surface, font, code, x, y, colour565(ink), 0, nullptr);
    }
}

void clippedText(Surface * surface, File font, const char * text, int x, int y, uint16_t ink, Rect clip)
{
    for (const unsigned char code : std::string_view{text})
    {
        x += glyph(surface, font, code, x, y, colour565(ink), 0, &clip);
    }
}

int briefLetter(Surface * surface, File font, unsigned char code, int x, int y, uint16_t ink, int fade)
{
    for (int i = 0; i < 4; i++)
    {
        glyph(surface,
              font,
              code,
              x + ((binary::parity(i) != 0) ? 1 : -1),
              y + ((binary::masked(i, 2U) != 0) ? 1 : -1),
              colour565(palette::paper),
              fade,
              nullptr);
    }

    return glyph(surface, font, code, x, y, colour565(ink), fade, nullptr);
}
