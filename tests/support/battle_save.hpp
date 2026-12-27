#pragma once

#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/session.hpp"
#include "support/private_directory.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <new>

namespace test_support
{

struct BattleSave : PrivateDirectory
{
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    BattleSave()
    {
        REQUIRE(game);
        game->saves = root.c_str();
        auto & session = game->session;
        session.flags = session_flag::quickBattle;
        session.round = 1;
        session.battle = std::make_unique<Battle>();
        session.battle->noSelection = true;
    }
};

} // namespace test_support
