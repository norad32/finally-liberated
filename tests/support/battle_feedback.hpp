#pragma once

#include "fl/audio/battle_sound.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace test_support
{

struct Sample
{
    std::string site;
    int key;
    int volume;
    int pan;

    bool operator==(const Sample &) const = default;
};

struct BattleFeedback
{
    UnitType type{.voice = 4};
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};
    static inline std::vector<Sample> samples;

    BattleFeedback()
    {
        REQUIRE(game);
        game->session.battle = std::make_unique<Battle>();
        game->session.count = 1;
        game->session.units.front().unitType = &type;
        game->options.effects = 57;
        game->options.voices = 39;
        samples.clear();
        battle_sound::listen(*game);
        game->observeSample = [](const char * site, int key, int volume, int pan)
        { samples.push_back({.site = site, .key = key, .volume = volume, .pan = pan}); };
    }
};

} // namespace test_support
