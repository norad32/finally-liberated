#pragma once

#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>

namespace test_support
{

struct CampaignSave : BattleSave
{
    Session & session = game->session;

    CampaignSave()
    {
        game->root = root.c_str();
        session.flags = 0;
        session.side = faction_id::imperial;
        session.difficulty = 75;
        session.scenes_seen = 3;
        session.forceCount = 1;
        session.armies.front().companies = 1;
        session.victory = true;
    }

    [[nodiscard]] std::string autosave() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        return read("0.dat");
    }
};

} // namespace test_support
