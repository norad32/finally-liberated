#pragma once

#include "fl/game.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>

namespace test_support
{

struct RosterSave : BattleSave
{
    Session & session = game->session;
    CampaignForce & force = session.forces.front();

    void useOpeningBattle()
    {
        session.flags = session_flag::opening;
        session.difficulty = 75;
    }

    void useCampaignForce()
    {
        session.flags = 0;
        session.difficulty = 75;
        session.scenes_seen = 3;
        session.forceCount = 1;
        session.armies.front().companies = 1;
        force.companies = 1;
        force.roster.mask = 1;
    }

    [[nodiscard]] std::string savedRoster() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // After the first presence word, or the campaign's empty regions and force count.
        constexpr size_t quickOffset = 2335;
        constexpr size_t campaignOffset = 2383;
        return data.substr(session.flags == session_flag::quickBattle ? quickOffset : campaignOffset);
    }
};

} // namespace test_support
