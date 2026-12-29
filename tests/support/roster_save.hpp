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
    CampaignRegiment & campaignRegiment = session.campaignRegiments.front();

    void useOpeningBattle()
    {
        session.flags = session_flag::opening;
        session.difficulty = 75;
    }

    void useCampaignRegiment()
    {
        session.flags = 0;
        session.difficulty = 75;
        session.scenes_seen = 3;
        session.campaignRegimentCount = 1;
        session.armies.front().companies = 1;
        campaignRegiment.companies = 1;
        campaignRegiment.roster.mask = 1;
    }

    [[nodiscard]] std::string savedRoster() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // After the first presence word, or the campaign's empty regions and regiment count.
        constexpr size_t quickBattleOffset = 2335;
        constexpr size_t campaignOffset = 6543;
        return data.substr(session.flags == session_flag::quickBattle ? quickBattleOffset : campaignOffset);
    }
};

} // namespace test_support
