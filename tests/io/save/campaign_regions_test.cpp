#include "fl/game.hpp"
#include "support/campaign_save.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::CampaignSave;

// The regional table follows the session, shared turn, difficulty and version.
constexpr auto regions = 2339;

struct StackedSave : CampaignSave
{
    std::array<uint8_t, 4130> resident{};
    std::array<uint8_t, 4133> mobile{};

    StackedSave()
    {
        resident.back() = 'R';
        mobile.at(4129) = 'M';
        mobile.at(4130) = 'A';
        mobile.at(4131) = 'B';
        mobile.at(4132) = 'C';
        auto & region = session.regions.at(5);
        region.retained_count = 0x82;
        region.retained = {.p = resident.data(), .left = resident.size()};
        region.mobile = {.p = mobile.data(), .left = mobile.size()};
        region.mobile_kind = 0x30;
    }

    // Five empty regions and one stacked count precede the resident.
    static constexpr auto mobileStart = regions + 6 + 4130;
};

} // namespace

TEST_CASE_METHOD(CampaignSave, "SaveSlot_Should_ReplaceRegionalScenarioInImportedPrefix", "[io][save][campaign]")
{
    std::array<uint8_t, 92> prefix{};
    prefix.back() = 1;
    auto & region = session.regions.front();
    region.prefix = {.p = prefix.data(), .left = prefix.size()};
    region.scenario = 0x2345;
    CHECK(autosave().substr(regions + 89, 3) == "\x45\x23\x01"sv);
}

TEST_CASE_METHOD(CampaignSave, "SaveSlot_Should_KeepOriginalScenario_If_BelowRegionalRange", "[io][save][campaign]")
{
    std::array<uint8_t, 91> prefix{};
    prefix.at(89) = 0x2b;
    prefix.back() = 3;
    auto & region = session.regions.front();
    region.prefix = {.p = prefix.data(), .left = prefix.size()};
    region.scenario = 0x20ff;
    CHECK(autosave().substr(regions + 89, 2) == "\x2b\x03"sv);
}

TEST_CASE_METHOD(CampaignSave, "SaveSlot_Should_OmitGarrison_If_TransferredToPlayer", "[io][save][campaign]")
{
    std::array<uint8_t, 4133> prefix{'A', 1};
    prefix.back() = 'B';
    auto & region = session.regions.front();
    region.prefix = {.p = prefix.data(), .left = prefix.size()};
    region.garrison = {.p = &prefix.at(2), .left = 4130};
    session.forces.front().source = region.garrison;
    CHECK(autosave().substr(regions, 3) == "A\0B"sv);
}

TEST_CASE_METHOD(StackedSave, "SaveSlot_Should_ClearDefeatedResidentCompanyCountAndMask", "[io][save][campaign]")
{
    resident.at(26) = 2;
    resident.at(30) = 9;
    resident.at(29) = 7;
    session.regions.at(5).resident_defeated = true;
    CHECK(autosave().substr(regions + 6 + 26, 5) == "\0\0\0\x07\0"sv);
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
    session.regions.at(5).mobile.left = 4129;
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
