#pragma once

#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/platform/files.hpp"
#include "support/private_directory.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace test_support
{

inline std::string littleWord(uint16_t value)
{
    return {static_cast<char>(value), static_cast<char>(value >> 8U)};
}

inline std::string littleDword(uint32_t value)
{
    return littleWord(static_cast<uint16_t>(value)) + littleWord(static_cast<uint16_t>(value >> 16U));
}

// Two single-pixel frames, red and blue, on the same page.
inline std::string spritePageBytes()
{
    std::string page = "(C) 1996 H.D.I. Version 3.";
    page.resize(34);
    page += littleDword(2) + littleDword(46) + littleDword(68);

    for (const uint16_t pixel : {0x7c00, 0x001f})
    {
        page += littleDword(22) + littleWord(0) + littleWord(0) + littleWord(4) + littleWord(1) + littleWord(1);
        page += littleWord(0) + littleWord(0) + littleWord(1) + littleWord(pixel);
    }

    return page;
}

struct Step
{
    int16_t page{1};
    uint16_t frame{};
    int16_t duration{10};
    int16_t direction{1};
    int16_t dx{};
    int16_t dy{};
    uint8_t channel{};
    bool damaged{};
    int16_t depth{};
};

struct Action
{
    uint32_t key;
    std::vector<Step> steps;
};

inline std::string actionSet(const std::vector<Action> & actions, uint16_t channels = 1)
{
    std::string directory;
    std::string body;
    uint16_t total = 0;

    for (const auto & action : actions)
    {
        // Stale directory offsets occur in real sets. Rows follow directory order.
        directory += littleDword(0xffffffffU) + littleDword(action.key);
        const auto count = static_cast<uint16_t>(action.steps.size());
        total += count;
        body += littleWord(count) + littleWord(0);

        for (const auto & step : action.steps)
        {
            body += littleWord(step.page) + littleWord(step.frame) + littleWord(step.duration) + littleWord(step.direction);
            body += littleWord(step.dx) + littleWord(step.dy);
            body += static_cast<char>(step.channel);
            body += static_cast<char>(step.damaged);
            body += littleWord(step.depth);
        }
    }

    return "(C) 1996 H.D.I. Action Set Version 1.00\x1a" + littleWord(total) +
           littleWord(static_cast<uint16_t>(actions.size())) + littleWord(channels) + directory + body;
}

inline std::string archive(std::initializer_list<std::pair<std::string, std::string>> entries)
{
    std::string header = "MUK file (C) Holistic Design 1997\x1a";
    header.resize(40);
    header += littleWord(static_cast<uint16_t>(entries.size())) + littleWord(100);
    header.resize(56);
    std::string body;

    for (const auto & [name, data] : entries)
    {
        auto field = name;
        field.resize(13);
        header += field + littleDword(static_cast<uint32_t>(56 + (21 * entries.size()) + body.size())) +
                  littleDword(static_cast<uint32_t>(data.size()));
        body += data;
    }

    return header + body;
}

struct SpriteFiles : PrivateDirectory
{
    UnitType type{.key = 1};
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    SpriteFiles()
    {
        REQUIRE(game);
        game->root = root.c_str();
        REQUIRE(std::filesystem::create_directory(root / "cel"));
        write("cel/page0001.cel", spritePageBytes());
    }

    void preview(const std::vector<Action> & actions, uint16_t channels = 1) const
    {
        write("set.muk", archive({{"set0001.bin", actionSet(actions, channels)}}));
        REQUIRE(readAsset(game->root, "set.muk", &game->setup.sets));
        art::loadPreview(game.get(), game->setup.preview, &type);
    }

    [[nodiscard]] uint16_t pixel(uint32_t now, int x = 1) const
    {
        game->setup.plane.allocate(3);
        REQUIRE(game->setup.plane);
        art::drawPreview(game.get(), game->setup.preview, {.w = 3, .h = 1}, 1, 0, now);
        return game->surface.pixels.front().at(x);
    }
};

} // namespace test_support
