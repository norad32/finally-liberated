#include "fl/io/save.hpp"
#include "support/campaign_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct CounterattackSave : test_support::CampaignSave
{
    CounterattackSave()
    {
        session.campaignTurn = 4;
        session.campaignRegimentCount = 2;
        session.campaignRegimentIndex = 1;
        session.campaignRegiments.front().name.front() = 'A';
        session.campaignRegiments.front().actions = 1;
        session.campaignRegiments.at(1).name.front() = 'B';
        session.regions.front().garrisonCount = 1;
    }
};

} // namespace

TEST_CASE_METHOD(CounterattackSave, "SaveSlot_Should_KeepRegimentOrder_If_SecondRegimentAttacks", "[io][save][campaign]")
{
    const auto data = autosave();
    // After 40 empty region records and the regiment count.
    CHECK(data.substr(6543, 1) + data.substr(6543 + 4130, 1) == "AB");
}

TEST_CASE_METHOD(CounterattackSave, "SaveSlot_Should_RecordSelectedRegimentAfterLooseReserves", "[io][save][campaign]")
{
    session.reserve_detachments.count = 1;
    session.reserve_detachments.records.front().back() = 'Z';
    const auto data = autosave();
    // The two empty tactical players and battle framing occupy the last 206 bytes.
    CHECK(data.substr(data.size() - 211, 5) == "Z\x01\0\0\0"sv);
}

TEST_CASE_METHOD(CounterattackSave, "SaveSlot_Should_IncludeThirdRegiment_If_ReinforcementArrived", "[io][save][campaign]")
{
    session.campaignTurn = 5;
    session.campaignRegimentCount = 3;
    CHECK(autosave().substr(6539, 4) == "\x03\0\0\0"sv);
}
