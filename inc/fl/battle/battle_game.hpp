#pragma once

#include "fl/battle/battlefield.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/event.hpp"
#include "fl/core/options.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"
#include <cstdint>

// Everything the battle rules need. Game adds the screen, the sound and the campaign.
struct BattleGame
{
    Battlefield & battlefield; // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members) part of Game::session
    int sharedTurn{};
    uint32_t now{};
    Random rng{};
    EventSink events;
    Options options{};
    CatalogStorage catalog;
    CommandLog * commandLog{};               // Receives the orders of the players if set.
    void (*searchStep)(BattleGame & game){}; // Called now and then while the computer searches.
};
