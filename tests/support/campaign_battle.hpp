#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/campaign/regiments.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/session.hpp"
#include "support/edited_battle.hpp"
#include "support/regiment.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace test_support
{

// The player's second regiment attacks region five, where one or two Ork regiments stand.
struct CampaignBattle : EditedBattle
{
    using Bytes = std::vector<uint8_t>;
    static constexpr int target = 5;
    static constexpr int guard = 0x30;
    Session & session = game->session;

    explicit CampaignBattle(bool stacked = false, bool defended = true)
    {
        writeRegions(stacked, defended);
        session.flags = 0;
        session.armyType = army_type::imperial;
        session.difficulty = 100;
        session.campaignTurn = 3;
        session.enemyRegion = target;
        session.scenario = 800;
        session.campaignRegimentCount = 2;
        const std::array campaignRegiments{regiment(2, true, 1), regiment(4, true, 0)};

        for (size_t i = 0; i < campaignRegiments.size(); i++)
        {
            Reader reader = readerOf(campaignRegiments.at(i));
            REQUIRE(readCampaignRegiment(&session.campaignRegiments.at(i), &reader, &game->catalogue));
        }

        selectCampaignRegiment(&session, 1);
        session.armies.front().armyType = army_type::imperial;
        session.armies.at(1).armyType = army_type::ork;
        session.armies.at(1).human = false;
        session.armies.front().detachmentSlots.front() = 1;
        session.units.front().flags |= unit_flag::acted;
    }

    void writeRegions(bool stacked, bool defended)
    {
        Bytes regions;
        const auto append = [&regions](const auto & record) { regions.append_range(save_io::encode(record)); };
        append(uint32_t{0x410});

        for (int i = 0; i < map_limits::regionCount; i++)
        {
            save_io::roster_file::RegionRecord region{.x = 100, .y = 100, .scenario = 800};
            std::ranges::copy(std::string_view{"PLAIN.MPP"}, region.map.begin());
            region.neighbours.fill(-1);
            region.neighbours.front() = static_cast<int8_t>((i + 1) % map_limits::regionCount);
            append(region);
            append(uint8_t{0});  // No reward regiment
            append(uint32_t{0}); // or rewards
            const bool both = stacked && (i == target);
            append(static_cast<uint8_t>(both ? 0x82 : 1));
            regions.append_range(regiment(i, defended && (i == target), 1));

            if (both)
            {
                regions.append_range(regiment(i, true, guard));
            }

            append(std::array<uint32_t, 2>{});
        }

        Reader reader = readerOf(regions);
        REQUIRE(readRegions(&reader, session.regions, &game->random, &game->catalogue));
        session.regionCount = map_limits::regionCount;
    }

    void reload() const
    {
        const auto saved = saveSlot(game.get(), 2, "Campaign");
        INFO((saved ? std::string{} : saved.error().detail));
        REQUIRE(saved);
        endSession(game.get());
        const auto loaded = loadSlot(game.get(), 2);
        INFO((loaded ? std::string{} : loaded.error().detail));
        REQUIRE(loaded);
    }

    void checkCampaignDamage(auto change, std::string_view reason) const
    {
        const auto loaded = loadEdited(
            [&change](auto & saved)
            {
                REQUIRE(saved.campaign);
                change(*saved.campaign);
            });
        checkFailure(loaded, reason);
    }
};

} // namespace test_support
