#include "fl/surface.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>

TEST_CASE("Blit_Should_KeepDestinationColour_If_MaskedPixelIsTransparent", "[render][surface]")
{
    auto surface = std::make_unique<Surface>();
    fill(surface.get(), {.x = 0, .y = 0, .w = 1, .h = 1}, 0x7c00);
    uint16_t transparent = 0x0020;
    const Image image{.width = 1, .height = 1, .frames = 1, .pixels = &transparent};

    blit(surface.get(), &image, 0, 0, 0, true);
    presentRgb(surface.get());

    constexpr std::array<uint8_t, 3> red{255, 0, 0};
    CHECK(surface->rgb.front().front() == red);
}

TEST_CASE("Blit_Should_KeepSourceAlignment_If_LeftEdgeIsClipped", "[render][surface]")
{
    auto surface = std::make_unique<Surface>();
    std::array<uint16_t, 2> pixels{0xf800, 0x001f};
    const Image image{.width = 2, .height = 1, .frames = 1, .pixels = pixels.data()};

    blit(surface.get(), &image, 0, -1, 0, false);
    presentRgb(surface.get());

    constexpr std::array<uint8_t, 3> blue{0, 0, 255};
    CHECK(surface->rgb.front().front() == blue);
}
