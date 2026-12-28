#include "fl/io/save.hpp"
#include "support/campaign_save.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::CampaignSave;

// The regional table follows the session, shared turn, difficulty and version.
constexpr size_t regions = 2339;
// An empty region has names, a place, a scenario and empty lists.
constexpr size_t scenarioOffset = 89;
constexpr size_t garrisonOffset = 91;
constexpr size_t regimentOffset = 97;
constexpr size_t emptyRegion = 105;
constexpr size_t stackedRegion = regions + (5 * emptyRegion) + regimentOffset;

struct StackedSave : CampaignSave
{
    std::array<uint8_t, 4130> resident{};
    std::array<uint8_t, 4133> mobile{};

    StackedSave()
    {
        resident.back() = 'R';
        // Companies follow.
        mobile.at(26) = 1;
        mobile.at(4129) = 'M';
        mobile.at(4130) = 'A';
        mobile.at(4131) = 'B';
        mobile.at(4132) = 'C';
        auto & region = session.regions.at(5);
        region.retainedCount = 0x82;
        region.retained.assign(resident.begin(), resident.end());
        region.mobile.assign(mobile.begin(), mobile.end());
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

TEST_CASE_METHOD(CampaignSave, "SaveSlot_Should_KeepGarrisonOfRegion", "[io][save][campaign]")
{
    session.regions.front().garrison = {'A', 'B'};
    CHECK(autosave().substr(regions + garrisonOffset, 3) == "\x01"
                                                            "AB");
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_ClearDefeatedResidentCompanyCountAndMask", "[io][save][campaign]")
{
    auto & region = session.regions.at(5);
    region.retained.at(26) = 2;
    region.retained.at(30) = 9;
    region.retained.at(29) = 7;
    region.residentDefeated = true;
    CHECK(autosave().substr(stackedRegion + 26, 5) == "\0\0\0\x07\0"sv);
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_UseDestinationAndOrderForMobileRegiment", "[io][save][campaign]")
{
    CHECK(autosave().substr(mobileStart + 32, 2) == "\x05\x30"sv);
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_BorrowResidentGridForMobileRegiment", "[io][save][campaign]")
{
    CHECK(autosave().at(mobileStart + 4129) == 'R');
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_KeepMobileCompaniesAfterSharedGrid", "[io][save][campaign]")
{
    CHECK(autosave().substr(mobileStart + 4130, 3) == "ABC");
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_PreserveAutosave_If_MobileGridIsIncomplete", "[io][save][campaign]")
{
    write("0.dat", "previous");
    session.regions.at(5).mobile.resize(4129);
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
