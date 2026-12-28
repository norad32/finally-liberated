#pragma once

#include "fl/buffer.hpp"
#include "fl/io/asset.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace canvas
{

inline constexpr int width = 640;
inline constexpr int height = 480;

} // namespace canvas

namespace viewport
{

inline constexpr int mapLeft = 490;
inline constexpr int mapTop = 10;
inline constexpr int mapRight = 630;
inline constexpr int mapBottom = 150;
inline constexpr int width = 480;
inline constexpr int height = 448;
inline constexpr size_t area = static_cast<size_t>(width) * height;
inline constexpr size_t paddedArea = static_cast<size_t>(canvas::width) * height;

} // namespace viewport

namespace scroll_bar
{

inline constexpr int side = 16;
inline constexpr int fixedHeight = 3 * side;
inline constexpr int bottomFrame = 8;
inline constexpr int thumbFrame = 16;

} // namespace scroll_bar

namespace art
{

inline constexpr int previewWidth = 120;
inline constexpr int previewHeight = 136;
inline constexpr size_t previewArea = static_cast<size_t>(previewWidth) * previewHeight;
[[nodiscard]] inline int iconIndex(uint32_t offset) noexcept
{
    constexpr unsigned bytesPerIcon = sizeof(uint16_t) * 20 * 20;
    return static_cast<int>(offset / bytesPerIcon);
}
[[nodiscard]] inline int fontHeight(const File & font)
{
    return storage::at(font.contents(), 3);
}

} // namespace art

namespace palette
{

inline constexpr int red = 0x7c00;
inline constexpr int blue = 31;
// Blue, red, cyan and yellow, in the order of the armies.
inline constexpr std::array<int, 4> armies{blue, red, 0x2739, 0x7fe0};
inline constexpr int white = 0x7fff;
inline constexpr int light = 0x738e;
inline constexpr int paper = 0x421;
inline constexpr int dim = 0x3da6;
inline constexpr int highlight = 0x5248;
inline constexpr int bevelCorner = 0x4607;
inline constexpr unsigned halfMask = 0x7bcfU;
inline constexpr unsigned transparency = 32U;
[[nodiscard]] constexpr int disabled(int ink) noexcept
{
    constexpr unsigned channelMask = 0x3defU;
    return static_cast<int>((static_cast<unsigned>(ink) >> 1U) & channelMask);
}
[[nodiscard]] constexpr uint16_t half(uint16_t colour) noexcept
{
    return static_cast<uint16_t>(((unsigned{colour} >> 1U) & halfMask) | (colour & transparency));
}

} // namespace palette

struct Rect
{
    int x;
    int y;
    int w;
    int h;
};

struct Image
{
    int width;
    int height;
    int frames;
    uint16_t * pixels;

    [[nodiscard]] std::span<const uint16_t> view() const noexcept
    {
        const auto count = static_cast<size_t>(width) * height * frames;
        return {pixels, pixels != nullptr ? count : 0};
    }

    [[nodiscard]] std::span<uint16_t> view() noexcept { return {pixels, std::as_const(*this).view().size()}; }
};

// Image views can select a frame or borrow a strategic map work plane. Only the
// bitmap that decoded the pixels releases them.
class Bitmap : public Image
{
    storage::Buffer<uint16_t> storage_;

public:
    Bitmap() noexcept : Image{} {}
    ~Bitmap() = default;
    [[nodiscard]] Image asImage() const & noexcept
    {
        return {.width = width, .height = height, .frames = frames, .pixels = pixels};
    }
    [[nodiscard]] Image asImage() const && = delete;
    Bitmap(const Bitmap &) = delete;
    Bitmap & operator=(const Bitmap &) = delete;

    Bitmap(Bitmap && other) noexcept :
        Image{std::exchange(static_cast<Image &>(other), {})}, storage_{std::move(other.storage_)}
    {
    }

    Bitmap & operator=(Bitmap && other) noexcept
    {
        if (this != &other)
        {
            static_cast<Image &>(*this) = std::exchange(static_cast<Image &>(other), {});
            storage_ = std::move(other.storage_);
        }

        return *this;
    }

    [[nodiscard]] bool allocate(size_t count) noexcept
    {
        storage_.allocate(count);
        pixels = storage_.data();
        return pixels != nullptr;
    }
};

struct Surface
{
    std::array<std::array<uint16_t, canvas::width>, canvas::height> pixels;
    std::array<std::array<std::array<uint8_t, 3>, canvas::width>, canvas::height> rgb;
};

uint16_t colour565(uint16_t pixel);
bool imageLoad(const char * root, const char * name, Bitmap * bitmap, bool tga);
void blit(Surface * surface, const Image * image, int frame, int x, int y, bool mask);
void tile(Surface * surface, Rect rect, const Image * image);
void fill(Surface * surface, Rect rect, uint16_t ink);
void presentRgb(Surface * surface);
uint16_t composite(uint16_t source, uint16_t destination);
int textWidth(File font, const char * text);
int briefLetter(Surface * surface, File font, unsigned char code, int x, int y, uint16_t ink, int fade);
void paintText(Surface * surface, File font, const char * text, int x, int y, uint16_t ink);
void clippedText(Surface * surface, File font, const char * text, int x, int y, uint16_t ink, Rect clip);
