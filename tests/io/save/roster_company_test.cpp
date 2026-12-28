#include "fl/io/catalogue.hpp"
#include "support/roster_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::RosterSave;

} // namespace

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_NumberQuickBattleCompaniesByOriginalCompanySlot", "[io][save][roster]")
{
    session.armies.front().roster.mask = 8;
    session.armies.front().companies = 1;
    CHECK(savedRoster().substr(4130, 3) == "\0014\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_UseBothPresetCompanyLabels_If_OpeningBattle", "[io][save][roster]")
{
    useOpeningBattle();
    session.company.front() = {'I', 'I'};
    session.company.back() = {'R', 'e', 'd'};
    CHECK(savedRoster().substr(4130, 7) == "\002II\003Red"sv);
}

TEST_CASE_METHOD(RosterSave,
                 "SaveSlot_Should_KeepDetachmentSlotMaskSparse_If_CompanyHasEmptyDetachmentSlots",
                 "[io][save][roster]")
{
    useCampaignRegiment();
    const DetachmentCard card{.key = 100, .count = 1};
    campaignRegiment.cards.front() = &card;
    campaignRegiment.cards.at(1) = &card;
    campaignRegiment.detachmentSlots.front() = 1;
    campaignRegiment.detachmentSlots.at(1) = 4;
    CHECK(savedRoster().substr(4132 + 29, 1) == "\x09"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_KeepNextSerial_If_CampaignCompanyLostDetachments", "[io][save][roster]")
{
    useCampaignRegiment();
    campaignRegiment.roster.nextSerial.front() = 19;
    CHECK(savedRoster().at(4132 + 63) == 19);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_StartSerialAtOne_If_NewCampaignCompanyIsEmpty", "[io][save][roster]")
{
    useCampaignRegiment();
    CHECK(savedRoster().at(4132 + 63) == 1);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_KeepImportedCompanyCommanderBytesAfterTerminator", "[io][save][roster]")
{
    useCampaignRegiment();
    auto & original = campaignRegiment.originals.front();
    original.header = 2;
    original.bytes.resize(68);
    original.bytes.at(20) = 0xa1;
    campaignRegiment.roster.companyCommander.front().at(18) = 5;
    CHECK(savedRoster().substr(4132 + 18, 1) == "\xa1"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_UpdateImportedCursorAfterVariableLengthLabels", "[io][save][roster]")
{
    useCampaignRegiment();
    auto & original = campaignRegiment.originals.front();
    original.header = 7;
    original.bytes = {2, 'I', 'V', 3, 'R', 'e', 'd'};
    original.bytes.resize(73);
    campaignRegiment.roster.currentDetachmentSlot.front() = 3;
    CHECK(savedRoster().at(4137 + 25) == 3);
}
