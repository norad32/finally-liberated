#include "fl/battle/region.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/save_game.hpp"
#include "support/campaign_save.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::CampaignSave;

// The regional table follows the session, play mode, difficulty and version.
constexpr size_t regions = 2339;
// An empty region has names, a place, a scenario and empty lists.
constexpr size_t scenarioOffset = 89;
constexpr size_t rewardRegimentOffset = 91;
constexpr size_t regimentOffset = 97;
constexpr size_t emptyRegion = 105;
constexpr size_t stackedRegion = regions + (5 * emptyRegion) + regimentOffset;

// A regiment with one company that has no detachments.
save_io::SavedRegiment regiment(const char * company)
{
    save_io::SavedRegiment saved;
    saved.regiment.companies = saved.regiment.companyMask = 1;
    saved.companies.emplace_back().labels.front() = company;
    return saved;
}

struct StackedSave : CampaignSave
{
    Region & region = session.regions.at(5);

    StackedSave()
    {
        auto garrison = regiment("home");
        garrison.regiment.unknown2.back() = 7;
        garrison.regiment.places.back().back().unknown = 'R';
        auto mobile = regiment("ABC");
        mobile.regiment.places.back().back().unknown = 'M';
        region.garrisonCount = 0x82;
        region.garrisonDefeated = true;
        region.garrisonData = save_io::encode(garrison);
        region.mobile = save_io::encode(mobile);
        region.mobileKind = 0x30;
    }

    static constexpr size_t mobileStart = stackedRegion + 4130;
};

} // namespace

TEST_CASE_METHOD(CampaignSave, "SaveSlot_Should_WriteScenarioOfRegion", "[io][save][campaign]")
{
    session.regions.front().scenario = 0x2345;
    CHECK(autosave().substr(regions + scenarioOffset, 2) == "\x45\x23"sv);
}

TEST_CASE_METHOD(CampaignSave, "SaveSlot_Should_KeepMapOrderOfObjectives_If_BattleReversedThem", "[io][save][campaign]")
{
    auto & region = session.regions.front();
    region.objectiveCount = 2;
    region.mapObjectives = {{{1, 2}, {3, 4}}};
    region.objectives = {{{3, 4}, {1, 2}}};
    CHECK(autosave().substr(regions + emptyRegion, 16) == "\x01\0\0\0\x02\0\0\0\x03\0\0\0\x04\0\0\0"sv);
}

TEST_CASE_METHOD(CampaignSave, "SaveSlot_Should_KeepRewardRegimentOfRegion", "[io][save][campaign]")
{
    const auto rewardRegiment = save_io::encode(regiment("ABC"));
    session.regions.front().rewardRegiment = rewardRegiment;
    const auto data = autosave();
    CHECK(data.at(regions + rewardRegimentOffset) == 1);
    CHECK(data.substr(regions + rewardRegimentOffset + 1, rewardRegiment.size()) ==
          std::string{rewardRegiment.begin(), rewardRegiment.end()});
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_ClearDefeatedGarrisonCompanyCountAndMask", "[io][save][campaign]")
{
    CHECK(autosave().substr(stackedRegion + 26, 5) == "\0\0\0\x07\0"sv);
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_UseDestinationAndOrderForMobileRegiment", "[io][save][campaign]")
{
    CHECK(autosave().substr(mobileStart + 32, 2) == "\x05\x30"sv);
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_BorrowGarrisonGridForMobileRegiment", "[io][save][campaign]")
{
    CHECK(autosave().at(mobileStart + 4126) == 'R');
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_KeepMobileCompaniesAfterSharedGrid", "[io][save][campaign]")
{
    CHECK(autosave().substr(mobileStart + 4131, 3) == "ABC");
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_PreserveAutosave_If_MobileGridIsIncomplete", "[io][save][campaign]")
{
    write("0.dat", "previous");
    region.mobile.resize(4129);
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(StackedSave, "CaptureSave_Should_RejectMobileRegimentWithoutGarrison", "[io][save][campaign]")
{
    region.garrisonData.clear();
    const auto saved = captureSave(*game, 0, "Campaign");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(StackedSave, "CaptureSave_Should_RejectTruncatedGarrison", "[io][save][campaign]")
{
    region.garrisonData.pop_back();
    const auto saved = captureSave(*game, 0, "Campaign");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(CampaignSave, "CaptureSave_Should_RejectTruncatedRewardRegiment", "[io][save][campaign]")
{
    session.regions.front().rewardRegiment = {1};
    const auto saved = captureSave(*game, 0, "Campaign");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}
