#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/render/sprites.hpp"
#include "fl/session.hpp"
#include "fl/text.hpp"
#include "render/sprite_cache.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace
{

constexpr int pathBytes = 32;
constexpr int minimumPageBytes = 38;
constexpr int signatureBytes = 26;

bool decodeFrame(File file, int index, int direction, Sprite * image)
{
    constexpr size_t pageHeader = 34;
    constexpr size_t frameHeader = 14;
    Reader reader = {.p = file.bytes, .left = file.size, .failed = false};

    if (!reader.read(pageHeader))
    {
        return false;
    }

    const uint32_t count = dword(&reader);

    if ((count > reader.left / 4) || std::cmp_greater_equal(index, count))
    {
        return false;
    }

    take(&reader, sizeof(uint32_t) * index);
    const size_t offset = dword(&reader);

    if ((offset < pageHeader + (sizeof(uint32_t) * (1 + count))) || (offset >= file.size))
    {
        return false;
    }

    reader = Reader{.p = file.contents().subspan(offset).data(), .left = file.size - offset, .failed = false};
    const size_t bytes = dword(&reader);

    if ((bytes < frameHeader) || (bytes > file.size - offset))
    {
        return false;
    }

    const int anchorX = static_cast<int16_t>(word(&reader));
    const int anchorY = static_cast<int16_t>(word(&reader));
    const int depth = static_cast<int16_t>(word(&reader));
    const int width = word(&reader);
    const int height = word(&reader);
    reader.left = bytes - frameHeader;
    *image = Sprite{
        .runs = reader,
        .direction = direction,
        .depth = depth,
        .width = width,
        .height = height,
        .anchor_x = anchorX,
        .anchor_y = anchorY,
    };

    while (reader.left != 0U)
    {
        take(&reader, 4);
        const int length = word(&reader);

        if ((length == 0) || (take(&reader, sizeof(uint16_t) * length) == nullptr))
        {
            return false;
        }
    }

    return !reader.failed;
}

} // namespace

void freePages(Session * session)
{
    session->view.sheets.clear();
    session->view.pages.clear();
}

bool spritePage(Game * game, int number, File * out)
{
    for (const auto & page : game->session.view.pages)
    {
        if (page.number != number)
        {
            continue;
        }

        *out = page.file.asFile();
        return true;
    }

    std::array<char, pathBytes> path{};
    text::write(path, "cel/page%04d.cel", number);
    Asset file;

    if (!readAsset(game->root, path.data(), &file) || (file.size < minimumPageBytes) ||
        (memcmp(file.bytes, "(C) 1996 H.D.I. Version 3.", signatureBytes) != 0))
    {
        return false;
    }

    auto * p = sprite_art::prepend(game->session.view.pages);

    if (p == nullptr)
    {
        return false;
    }

    p->file = std::move(file);
    p->number = number;
    *out = p->file.asFile();
    return true;
}

bool cel(Game * game, int number, int index, int direction, Sprite * image)
{
    File file{};

    if (!spritePage(game, number, &file) || (index < 0) || ((direction != -1) && (direction != 1)))
    {
        return false;
    }

    return decodeFrame(file, index, direction, image);
}
