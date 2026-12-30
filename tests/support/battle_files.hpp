#pragma once

#include "support/private_directory.hpp"
#include "support/sprite_files.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace test_support
{

// Minimal, synthetic resources for entering a Quick Battle through the save loader.
struct BattleFiles : PrivateDirectory
{
    BattleFiles()
    {
        for (const auto * directory : {"mpp", "til", "bin", "tga", "cel"})
        {
            REQUIRE(std::filesystem::create_directory(root / directory));
        }

        writeMap();
        writeControls();
        writeSprites();
    }

private:
    void writeMap() const
    {
        // One flat tile, no buildings or decorations. The map includes four
        // padding rows at either end of its 70 playable rows.
        write("til/plain.til", "Tileset (C) 1996 HDI Ver 3.00\x1a" + littleDword(1) + littleDword(0) + std::string(2051, 0));
        std::string map = "Copyright H.D.I., Version ";
        map.resize(40);
        map += littleWord(50) + littleDword(176 + (70 * 78)) + littleWord(70) + littleWord(78);
        map += "plain" + std::string(4, 0);

        for (int i = 1; i < 14; i++)
        {
            map += "!empty!" + std::string(2, 0);
        }

        map.append((70 * 78 * 2) + 4, 0);
        write("mpp/PLAIN.MPP", map);
    }

public:
    static std::string resources(std::initializer_list<std::pair<std::string, std::string>> entries)
    {
        std::string directory = "(C) H.D.I. V1.0\x1a";
        std::string data;
        const auto start = directory.size() + (16 * (entries.size() + 1));

        for (const auto & [name, bytes] : entries)
        {
            auto field = name;
            field.resize(12);
            directory += field + littleDword(static_cast<uint32_t>(start + data.size()));
            data += bytes;
        }

        return directory + std::string(12, 0) + littleDword(static_cast<uint32_t>(start + data.size())) + data;
    }

    static std::string image(uint32_t width, uint32_t height, uint32_t frames)
    {
        const auto bytes = size_t{width} * height * frames * 2;
        return littleDword(100) + littleDword(width) + littleDword(height) + std::string(bytes, 0);
    }

    static std::string deploymentDialog()
    {
        const auto button = control();
        auto brief = std::string(10, 0) + littleWord(19) + littleDword(6) + littleDword(121) + std::string(30, 0);

        for (int i = 0; i < 18; i++)
        {
            brief += button;
        }

        return brief;
    }

    static std::string control()
    {
        return littleDword(7) + littleDword(100) + std::string(8, 0) + littleDword(1) + littleDword(1) + std::string(14, 0) +
               littleWord(11) + "bin/key.img";
    }

    void writeBikeSprites() const
    {
        constexpr std::array<int16_t, 8> dx{0, 1, 2, 1, 0, -1, -2, -1};
        constexpr std::array<int16_t, 8> dy{-1, -1, 0, 1, 1, 1, 0, -1};
        constexpr std::array<int16_t, 8> descent{-1, 0, 1, 1, 1, 1, 1, 0};
        std::vector<Action> bike{{.key = 8, .steps = {{}}}};
        for (uint32_t facing = 0; facing < 8; facing++)
        {
            for (const auto base : {0U, 0x20U, 0x200U, 0x400U})
            {
                bike.push_back({.key = base + facing, .steps = {{}}});
            }
            const Step level{.dx = dx.at(facing), .dy = dy.at(facing)};
            const Step horizontal{.dx = dx.at(facing)};
            bike.push_back({.key = 16 + facing, .steps = {level}});
            if (facing % 2 != 0)
            {
                bike.back().steps.push_back(horizontal);
            }
            bike.push_back(
                {.key = 0x4008 + facing, .steps = {{.duration = 20, .dx = dx.at(facing), .dy = descent.at(facing)}}});
            if ((facing == 2) || (facing == 6))
            {
                bike.back().steps.push_back(horizontal);
            }
        }
        REQUIRE(std::filesystem::create_directory(root / "set"));
        write("set/set0003.bin", actionSet(bike));
    }

private:
    void writeControls() const
    {
        const auto button = control();
        auto panel = std::string(10, 0) + littleWord(31) + button + button;

        for (int speed = 1; speed <= 5; speed++)
        {
            panel += littleDword(1) + littleDword(3200 + speed) + std::string(36, 0);
        }

        for (int i = 2; i < 26; i++)
        {
            panel += button;
        }

        auto messages = littleWord(5);

        for (const auto id : {0x275e, 10016, 0x274f, 10051})
        {
            messages += littleWord(id) + littleWord(1) + "?";
        }

        messages += littleWord(10030) + littleWord(5) + "%s %d";
        write("spmarine.res", resources({{"NewBrief", deploymentDialog()}}));
        write("tactical.res", resources({{"MouseMess", messages}, {"Main", panel}}));
        write("char77.fnt", std::string(4, 0));
        write("bin/key.img", image(1, 1, 3));
        write("bin/scroll.img", image(1, 1, 1));
        write("bin/mousex.img", image(1, 1, 1));
        write("bin/left.img", image(40, 40, 3));
        write("bin/right.img", image(40, 40, 3));
        write("bin/grnvet.img", image(8, 6, 4));
        const auto blank =
            littleWord(0) + '\x02' + std::string(9, 0) + littleWord(1) + littleWord(1) + littleWord(16) + littleWord(0);

        for (const auto * name : {"batt_1", "setup", "im1", "or1", "tactical", "ork_tact"})
        {
            write(std::string("tga/") + name + ".tga", blank);
        }
    }

    void writeSprites() const
    {
        // Eight facings, with one repeatable drive step per direction.
        static constexpr std::array<int16_t, 8> dx{0, 2, 4, 2, 0, -2, -4, -2};
        static constexpr std::array<int16_t, 8> dy{-2, -1, 0, 1, 2, 1, 0, -1};
        std::vector<Action> vehicle;

        for (uint32_t i = 0; i < 8; i++)
        {
            vehicle.push_back({.key = i, .steps = {{}}});
            vehicle.push_back({.key = 16 + i, .steps = {{.dx = dx.at(i), .dy = dy.at(i)}}});

            vehicle.push_back({.key = 0x20 + i, .steps = {{}}});
            vehicle.push_back({.key = 0x400 + i, .steps = {{}}});
            // The flyer and its shadow share the same eight-frame fall.
            vehicle.push_back({.key = 0x200 + i, .steps = std::vector<Step>(8)});
            vehicle.push_back({.key = 0x800 + i, .steps = {{.dy = -1}}});
            vehicle.push_back({.key = 0x1000 + i, .steps = {{.dy = 1}}});
        }

        // Reuse the same one-pixel frame for all markers and effects.
        std::vector<Action> effects;
        effects.reserve(7);

        for (uint32_t i = 0; i < 7; i++)
        {
            effects.push_back({.key = i, .steps = std::vector<Step>(20)});
        }

        const auto unitSheet = actionSet(vehicle);
        const auto sheet = actionSet(effects);
        write("cel/page0001.cel", spritePageBytes());
        write("set.muk",
              archive({
                  {"set0001.bin", unitSheet},
                  {"set0002.bin", unitSheet},
                  {"set1106.bin", unitSheet},
                  {"set3122.bin", unitSheet},
                  {"set0871.bin", sheet},
                  {"set0892.bin", sheet},
                  {"set0893.bin", sheet},
                  {"set0975.bin", sheet},
                  {"set0983.bin", actionSet({{.key = 0, .steps = std::vector<Step>(6)}})},
                  {"set0995.bin", sheet},
                  {"set0997.bin", sheet},
                  {"set0999.bin", sheet},
              }));
    }
};

} // namespace test_support
