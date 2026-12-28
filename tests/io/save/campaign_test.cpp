#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/campaign/regiments.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/session.hpp"
#include "support/quick_battle.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

namespace roster_file = save_io::roster_file;

using Bytes = std::vector<uint8_t>;

void append(Bytes & bytes, const auto & record)
{
    bytes.append_range(save_io::encode(record));
}

// A regiment with one company and one detachment, or an empty one.
Bytes regiment(int region, bool manned, int actions)
{
    Bytes bytes;
    roster_file::RegimentRecord record;
    record.companies = record.companyMask = static_cast<uint8_t>(manned);
    record.region = static_cast<uint8_t>(region);
    record.actions = static_cast<uint8_t>(actions);

    for (auto & strip : record.places)
    {
        strip.fill({.x = 10, .y = 10, .facing = 4});
    }

    append(bytes, record);

    if (manned)
    {
        constexpr uint16_t card = 123;
        bytes.insert(bytes.end(), {1, 'A', 0});
        append(bytes, roster_file::CompanyRecord{.detachments = 1, .detachmentSlotMask = 1, .nextSerial = 2});
        append(bytes, roster_file::DetachmentRecord{.serial = 1, .strength = 1, .live = {0x80, 0, 0}, .card = card});
    }

    return bytes;
}

// The player's second regiment attacks region five, where one or two Ork regiments stand.
struct CampaignBattle : test_support::QuickBattle
{
    static constexpr int target = 5;
    static constexpr int guard = 0x30;
    Bytes regions;
    std::vector<Bytes> campaignRegiments;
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
        campaignRegiments = {regiment(2, true, 1), regiment(4, true, 0)};

        for (size_t i = 0; i < campaignRegiments.size(); i++)
        {
            Reader reader{.p = campaignRegiments.at(i).data(), .left = campaignRegiments.at(i).size(), .failed = false};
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
        append(regions, uint32_t{0x410});

        for (int i = 0; i < map_limits::regionCount; i++)
        {
            Bytes text(73);
            std::ranges::copy(std::string_view{"PLAIN.MPP"}, text.begin() + 49);
            regions.append_range(text);
            append(regions, std::array<int32_t, 2>{100, 100});
            append(regions,
                   std::array<int8_t, 8>{static_cast<int8_t>((i + 1) % map_limits::regionCount), -1, -1, -1, -1, -1, -1, -1});
            append(regions, uint16_t{800});
            append(regions, uint8_t{0});  // No reward regiment
            append(regions, uint32_t{0}); // or rewards
            const bool both = stacked && (i == target);
            append(regions, static_cast<uint8_t>(both ? 0x82 : 1));
            regions.append_range(regiment(i, defended && (i == target), 1));

            if (both)
            {
                regions.append_range(regiment(i, true, guard));
            }

            append(regions, std::array<uint32_t, 2>{});
        }

        Reader reader{.p = regions.data(), .left = regions.size(), .failed = false};
        REQUIRE(readRegions(&reader, session.regions, &game->random, &game->catalogue));
        session.regionCount = map_limits::regionCount;
    }

    void reload()
    {
        const auto saved = saveSlot(game.get(), 2, "Campaign");
        INFO((saved ? std::string{} : saved.error().detail));
        REQUIRE(saved);
        endSession(game.get());
        const auto loaded = loadSlot(game.get(), 2);
        INFO((loaded ? std::string{} : loaded.error().detail));
        REQUIRE(loaded);
    }
};

} // namespace

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RestoreCampaignBattle_If_DifficultyIsAny", "[io][save][campaign][roundtrip]")
{
    session.difficulty = GENERATE(75, 100, 150);
    const int difficulty = session.difficulty;
    reload();
    CHECK(session.difficulty == difficulty);
    CHECK(session.enemyRegion == target);
}

TEST_CASE_METHOD(CampaignBattle,
                 "LoadSlot_Should_RestoreCampaignBattle_If_OrderOfConquestsIsFree",
                 "[io][save][campaign][roundtrip]")
{
    const int campaignTurn = GENERATE(0, 3, 7);
    session.campaignTurn = static_cast<uint8_t>(campaignTurn);
    session.noCompanyCommander = true;
    reload();
    CHECK(std::cmp_equal(session.campaignTurn, campaignTurn));
    CHECK(session.noCompanyCommander);
    CHECK(session.campaignRegimentCount == 2);
    CHECK(session.campaignRegimentIndex == 1);
}

TEST_CASE_METHOD(CampaignBattle, "SaveSlot_Should_KeepEveryByteOfLoadedCampaign", "[io][save][campaign][roundtrip]")
{
    reload();
    REQUIRE(saveSlot(game.get(), 1, "Campaign"));
    endSession(game.get());
    REQUIRE(loadSlot(game.get(), 1));
    REQUIRE(saveSlot(game.get(), 3, "Campaign"));
    CHECK(read("3.dat") == read("1.dat"));
}

namespace
{

struct GuardedRegion : CampaignBattle
{
    GuardedRegion() : CampaignBattle{true} {}
};

// The player holds the region and an Ork regiment attacks it.
struct AttackedRegion : CampaignBattle
{
    AttackedRegion() : CampaignBattle{true, false} {}
};

} // namespace

TEST_CASE_METHOD(GuardedRegion, "LoadSlot_Should_SeparateSecondRegiment_If_RegionIsGuarded", "[io][save][campaign][roundtrip]")
{
    reload();
    const auto & region = session.regions.at(target);
    CHECK(!region.mobile.empty());
    CHECK(region.mobileKind == guard);
}

TEST_CASE_METHOD(AttackedRegion,
                 "LoadSlot_Should_RestoreBattle_If_OnlyAttackerStandsInRegion",
                 "[io][save][campaign][roundtrip]")
{
    reload();
    CHECK(session.enemyRegion == target);
    CHECK(session.regions.at(target).enemy.detachmentCount == 1);
}
