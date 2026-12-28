#pragma once

#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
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
    Random random{};
    EventSink events;
    Options options{};
    CatalogueStorage catalogue;
    OrderLog * orderLog{};
    void (*searchStep)(BattleGame & game){};
};
