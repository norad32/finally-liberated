#pragma once

#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/save_game.hpp"
#include "support/private_directory.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <new>
#include <string>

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
        session.turn = 1;
        session.battle = std::make_unique<Battle>();
        session.battle->noSelection = true;
    }

    // Whether the game allows saving now. These battles are too small to be loaded again.
    [[nodiscard]] bool isAllowed(int saveSlotNumber = 0) const
    {
        const auto saved = saveSlot(game.get(), saveSlotNumber, "Battle");
        return saved || (saved.error().kind == SaveFailure::NotLoadable);
    }

    // Most of these battles are too small to be loaded, so they are stored without that check.
    [[nodiscard]] bool store(int saveSlotNumber = 0) const
    {
        const auto saved = captureSave(*game, saveSlotNumber, "Battle");

        if (saved)
        {
            const auto bytes = save_io::encodeSave(*saved);
            write(std::to_string(saveSlotNumber) + ".dat", std::string{bytes.begin(), bytes.end()});
        }

        return saved.has_value();
    }
};

} // namespace test_support
