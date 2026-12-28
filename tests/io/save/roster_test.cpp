#include "fl/battle/army.hpp"
#include "fl/campaign/regiments.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "support/roster_save.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::RosterSave;

struct VeteranRegiment : RosterSave
{
    const UnitType type{.key = 102};
    DetachmentCard card{.key = 11017, .count = 3, .unitTypes = {&type, &type, &type}};
    std::vector<uint8_t> bytes;

    VeteranRegiment()
    {
        useCampaignRegiment();
        game->catalogue.detachmentCards = &card;
        game->catalogue.detachmentCardCount = 1;
        campaignRegiment.name = {'F', 'o', 'x'};
        campaignRegiment.actions = 1;
        campaignRegiment.roster.region = 8;
        campaignRegiment.labels.front().front() = {'I', 'V'};
        campaignRegiment.labels.front().back() = {'R', 'e', 'd'};
        campaignRegiment.cards.front() = &card;
        campaignRegiment.detachmentSlots.front() = 3;
        campaignRegiment.roster.serial.front() = 5;
        campaignRegiment.roster.nextSerial.front() = 9;
        campaignRegiment.roster.experience.front() = 2;
        campaignRegiment.roster.strength.front() = 2;
        campaignRegiment.roster.live.front() = 0xa00000U;
    }

    void restore(CampaignRegiment & destination)
    {
        // Imported regiments borrow the original name and deployment grid.
        const auto saved = savedRoster();
        bytes.assign(saved.begin(), saved.end());
        Reader reader{.p = bytes.data(), .left = bytes.size()};
        REQUIRE(readCampaignRegiment(&destination, &reader, &game->catalogue));
    }
};

constexpr size_t regimentBytes = 4130;

std::vector<uint8_t> named(char name)
{
    save_io::SavedRegiment saved;
    saved.regiment.name.front() = name;
    return save_io::encode(saved);
}

} // namespace

TEST_CASE_METHOD(VeteranRegiment,
                 "ReadCampaignRegiment_Should_RestoreNonAdjacentSurvivorsFromSavedRegiment",
                 "[io][save][roundtrip]")
{
    CampaignRegiment restored{};
    restore(restored);
    CHECK(restored.roster.live.front() == 0xa00000U);
}

TEST_CASE_METHOD(VeteranRegiment,
                 "ReadCampaignRegiment_Should_RestoreVacantSlotsBeforeSurvivingDetachment",
                 "[io][save][roundtrip]")
{
    CampaignRegiment restored{};
    restore(restored);
    CHECK(restored.detachmentSlots.front() == 3);
}

TEST_CASE_METHOD(VeteranRegiment, "SaveSlot_Should_ReproduceCampaignSaveAfterReimportingRegiment", "[io][save][roundtrip]")
{
    restore(campaignRegiment);
    const auto original = read("0.dat");
    REQUIRE(store());
    CHECK(read("0.dat") == original);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_KeepCompanyGapsInRegimentMask", "[io][save][roster]")
{
    session.armies.front().roster.mask = 9;
    session.armies.front().companies = 2;
    CHECK(savedRoster().substr(28, 4) == "\0\0\x09\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_LeaveStrategicGridEmpty_If_UnitsHaveDeployed", "[io][save][roster]")
{
    session.armies.front().anchors.front() = {.x = 11, .y = 24, .facing = 2};
    CHECK(savedRoster().substr(34, 16) == "\0\0\0\0\xfe\xff\xff\xff\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_OmitComputerRoster_If_QuickBattleIsSinglePlayer", "[io][save][roster]")
{
    CHECK(savedRoster().substr(4130, 12) == "\0\0\0\0\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_OmitFirstRoster_If_HumanPlaysSecond", "[io][save][roster]")
{
    session.viewer = 1;
    setOnlyHuman(session, 1);
    session.armies.at(1).source = named('B');
    const auto data = savedRoster();
    CHECK(data.starts_with("\x01\0\0\0B"sv));
    CHECK(data.substr(4 + regimentBytes, 8) == std::string(8, '\0'));
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_KeepBothImportedRosters_If_PlayingHotseat", "[io][save][roster]")
{
    session.armies.at(1).human = true;
    session.armies.front().source = named('A');
    session.armies.at(1).source = named('B');
    const auto data = savedRoster();
    CHECK(data.starts_with('A'));
    CHECK(data.substr(regimentBytes, 5) == "\x01\0\0\0B"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_UpdateRegionAndActions_If_RegimentWasImported", "[io][save][roster]")
{
    useCampaignRegiment();
    std::array<uint8_t, 4130> source{};
    source.at(32) = 8;
    source.at(33) = 1;
    campaignRegiment.source.assign(source.begin(), source.end());
    campaignRegiment.roster.region = 34;
    campaignRegiment.actions = 0;
    CHECK(savedRoster().substr(32, 2) == "\x22\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_PreserveImportedDeploymentGrid", "[io][save][roster]")
{
    useCampaignRegiment();
    std::array<uint8_t, 4130> source{};
    source.back() = 0xf3;
    campaignRegiment.source.assign(source.begin(), source.end());
    CHECK(savedRoster().substr(4129, 1) == "\xf3"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_PreserveAutosave_If_ImportedRegimentIsShort", "[io][save][roster]")
{
    useCampaignRegiment();
    write("0.dat", "previous");
    const std::array<uint8_t, 4129> source{};
    campaignRegiment.source.assign(source.begin(), source.end());
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
