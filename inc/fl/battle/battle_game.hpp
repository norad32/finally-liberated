#pragma once

#include "fl/battle/battlefield.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/event.hpp"
#include "fl/core/options.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <cstdint>

struct BattleGame
{
    Battlefield & battlefield; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members) part of Game::session
    int playMode{};
    uint32_t now{};
    Random rng{};
    EventSink events;
    Options options{};
    CatalogueStorage catalogue;
    CommandLog * commandLog{};
    void (*searchStep)(BattleGame & game){};
};
