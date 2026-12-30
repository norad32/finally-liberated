#include "fl/battle/battlefield.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/session.hpp"
#include "support/allocation_failure.hpp"
#include "support/briefing.hpp"
#include "support/regiment.hpp"
#include "support/sprite_files.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>

namespace
{

struct Preset
{
    std::unique_ptr<Session> session = std::make_unique<Session>();
    std::array<DetachmentCard, 4> cards{
        {
            {.key = 0x2b80, .cost = 100, .count = 1},
            {.key = 0x2b82, .cost = 100, .count = 1},
            {.key = 0x2b8c, .cost = 100, .count = 1},
            {.key = 0x2b8e, .cost = 100, .count = 1},
        },
    };
    Catalogue catalogue{.detachmentCards = cards.data(), .detachmentCardCount = cards.size()};
};

struct CampaignFiles : test_support::Briefing
{
    std::unique_ptr<Game> game = std::make_unique<Game>();
    UnitType tank{.key = 1, .cost = 100, .flags = unit_type_flag::vehicle, .halfMovementRate = 10};
    std::array<DetachmentCard, 5> cards{};

    CampaignFiles()
    {
        game->root = root.c_str();
        game->session.difficulty = 100;
        constexpr std::array<int16_t, 5> keys{0x2b8e, 0x2b8c, 0x2b82, 0x2b80, 123};
        for (auto [card, key] : std::views::zip(cards, keys))
        {
            card = {.key = key, .nationality = 1, .cost = 100, .count = 1, .unitTypes = {&tank}};
        }
        game->catalogue.detachmentCards = cards.data();
        game->catalogue.detachmentCardCount = cards.size();

        REQUIRE(std::filesystem::create_directory(root / "dat"));
        writeRegions(10, 10);
        write("dat/cmpldr.dat", test_support::littleDword(28) + std::string(size_t{28} * 73, 0));
        write("dat/dtchldr.dat", test_support::littleDword(1) + test_support::littleDword(1) + "Smith" + std::string(19, 0));
        writeBriefing();
    }

    void writeRegions(uint32_t x, uint32_t y, bool defended = true) const
    {
        using test_support::littleDword;
        const save_io::roster_file::RegionRecord region{.map = {"PLAIN.MPP"}, .scenario = 0x1200};
        const auto header = save_io::encode(region);
        std::string data = littleDword(0x410);
        for (int i = 0; i < map_limits::regionCount; i++)
        {
            data.append_range(header);
            data.append(5, 0);
            data += '\1';
            data.append_range(test_support::regiment(i, defended, 1));
            data += littleDword(0) + littleDword(1) + littleDword(x) + littleDword(y);
        }
        write("dat/cmpopn.dat", data);
    }
};

} // namespace

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_BriefTheCadets", "[battle][session]")
{
    REQUIRE(beginTutorial(game.get()));
    CHECK(game->screen == Screen::Briefing);
    CHECK(std::string_view{game->session.regiment.data()} == "Cadets");
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_DeployThreeDetachmentsAgainstTheGarrison", "[battle][session]")
{
    REQUIRE(beginTutorial(game.get()));
    const auto & session = game->session;
    REQUIRE(session.count == 4);
    CHECK(session.units.at(2).armyIndex == 0);
    CHECK(session.units.at(3).armyIndex == 1);
}

TEST_CASE_METHOD(CampaignFiles, "BeginCampaign_Should_IncludeTheExtraOpeningDetachment", "[battle][session]")
{
    REQUIRE(beginCampaign(game.get()));
    const auto & session = game->session;
    REQUIRE(session.count == 5);
    CHECK(session.units.at(3).armyIndex == 0);
    CHECK(session.units.at(4).armyIndex == 1);
}

TEST_CASE_METHOD(CampaignFiles, "BeginCampaign_Should_KeepTheChosenDifficulty", "[battle][session]")
{
    game->session.difficulty = 150;
    REQUIRE(beginCampaign(game.get()));
    CHECK(game->session.difficulty == 150);
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_UseTheAvailableDetachmentCommander", "[battle][session]")
{
    REQUIRE(beginTutorial(game.get()));
    const auto & commanders = game->session.armies.front().roster.detachmentCommanders;
    CHECK(std::string_view{commanders.front().data()} == "Smith");
}

TEST_CASE_METHOD(CampaignFiles,
                 "BeginTutorial_Should_StopBeforeDeployment_If_CommanderSelectionRunsOutOfMemory",
                 "[battle][session]")
{
    constexpr uint32_t count = 137;
    std::string commanders = test_support::littleDword(count);
    const std::string record = test_support::littleDword(1) + "Smith" + std::string(19, 0);
    for (uint32_t i = 0; i < count; i++)
    {
        commanders += record;
    }
    write("dat/dtchldr.dat", commanders);
    const test_support::AllocationFailure failure{count};
    const bool started = beginTutorial(game.get());
    REQUIRE(failure.triggered());
    CHECK_FALSE(started);
    CHECK(game->session.count == 0);
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_RejectMissingBattleFiles", "[battle][session]")
{
    const auto * file = GENERATE("dat/cmpopn.dat", "mpp/PLAIN.MPP", "dat/cmpldr.dat", "dat/dtchldr.dat", "spmarine.res");
    CAPTURE(file);
    REQUIRE(std::filesystem::remove(root / file));
    CHECK_FALSE(beginTutorial(game.get()));
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_RejectAnInvalidObjectiveCoordinate", "[battle][session]")
{
    const auto x = GENERATE(127U, 128U);
    const auto y = GENERATE(127U, 128U);
    CAPTURE(x, y);
    writeRegions(x, y);
    CHECK(beginTutorial(game.get()) == ((x == 127) && (y == 127)));
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_RequireAllThreeDetachmentCards", "[battle][session]")
{
    cards.front().key = 0;
    CHECK_FALSE(beginTutorial(game.get()));
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_RequireAnOpposingArmy", "[battle][session]")
{
    writeRegions(10, 10, false);
    CHECK_FALSE(beginTutorial(game.get()));
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_RequireTheCompleteCompanyCommanderRecord", "[battle][session]")
{
    const auto count = GENERATE(27U, 28U);
    CAPTURE(count);
    write("dat/cmpldr.dat", test_support::littleDword(count) + std::string(size_t{27} * 73, 0));
    CHECK_FALSE(beginTutorial(game.get()));
}

TEST_CASE_METHOD(CampaignFiles, "BeginTutorial_Should_RequireAtLeastOneCompleteDetachmentCommander", "[battle][session]")
{
    const auto count = GENERATE(0U, 1U);
    CAPTURE(count);
    write("dat/dtchldr.dat", test_support::littleDword(count));
    CHECK_FALSE(beginTutorial(game.get()));
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_FillAllFourOpeningSlotsInOrder", "[battle][session]")
{
    session->flags = session_flag::opening;
    REQUIRE(presetCards(session.get(), &catalogue));
    const auto & roster = session->armies.front().cards;
    CHECK(roster.front() == &cards.at(3));
    CHECK(roster.at(1) == &cards.at(2));
    CHECK(roster.at(2) == &cards.at(1));
    CHECK(roster.at(3) == &cards.front());
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_KeepTheTutorialGapInTheCompany", "[battle][session]")
{
    session->flags = session_flag::tutorial;
    cards.at(2).key = 0;
    REQUIRE(presetCards(session.get(), &catalogue));
    const auto & army = session->armies.front();
    CHECK(army.detachmentSlots.front() == 1);
    CHECK(army.detachmentSlots.at(1) == 3);
    CHECK(army.detachmentSlots.at(2) == 4);
    CHECK(army.cards.at(3) == nullptr);
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_RequireTheMissingTutorialCardInTheOpeningBattle", "[battle][session]")
{
    session->flags = session_flag::opening;
    cards.at(2).key = 0;
    CHECK_FALSE(presetCards(session.get(), &catalogue));
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_RejectAnEmptyDetachment", "[battle][session]")
{
    cards.front().count = 0;
    CHECK_FALSE(presetCards(session.get(), &catalogue));
}

TEST_CASE_METHOD(Preset, "PresetCards_Should_RequireAPositiveCost", "[battle][session]")
{
    cards.front().cost = GENERATE(-1, 0, 1);
    CAPTURE(cards.front().cost);
    CHECK(presetCards(session.get(), &catalogue) == (cards.front().cost == 1));
}
