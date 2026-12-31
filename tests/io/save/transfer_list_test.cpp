#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include "support/campaign_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::CampaignBattle;

struct Transfers : CampaignBattle
{
    Transfers() { REQUIRE(transfer_list::storeCompany(session, 0)); }

    void rejectCompany(auto change) const
    {
        checkCampaignDamage([&change](auto & campaign) { change(campaign.transferList.at(0)); }, "transfer list");
    }

    void rejectLooseDetachment(auto change) const
    {
        checkCampaignDamage(
            [&change](auto & campaign)
            {
                auto & detachment = campaign.looseDetachments.emplace_back(campaign.transferList.at(0).detachments.at(0));
                change(detachment);
            },
            "transfer list");
    }
};

struct TransferListSave : test_support::BattleSave
{
    Session & session = game->session;

    TransferListSave()
    {
        session.flags = session_flag::opening;
        session.difficulty = 75;
        session.armies.front().roster.region = 17;
        session.campaignRegiments.front().labels.front().front() = {'R', 'e', 'd'};
        session.campaignRegiments.front().labels.front().back() = {'I', 'V'};
    }

    [[nodiscard]] std::string savedTransferList() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // In this opening battle the lists follow an empty regiment. The regiment
        // index and a tactical battle with two empty players come next.
        constexpr size_t reserveOffset = 10741;
        constexpr size_t tailBytes = 4 + 206;
        REQUIRE(data.size() >= reserveOffset + tailBytes);
        return data.substr(reserveOffset, data.size() - reserveOffset - tailBytes);
    }
};

} // namespace

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RetainTransferredCompanyAndLooseDetachment", "[io][save][transfer-list]")
{
    const uint8_t home = GENERATE(39, 255);
    const auto loaded = loadEdited(
        [home](auto & saved)
        {
            auto & campaign = saved.campaign.value();
            auto & company = campaign.transferList.at(0);
            company.company.home = home;
            campaign.looseDetachments.push_back(company.detachments.at(0));
        });
    REQUIRE(loaded);
    const auto saved = captureSave(*game, 1, "Transfers");
    REQUIRE(saved);
    REQUIRE(saved->campaign);
    CHECK(saved->campaign->transferList.at(0).company.home == home);
    CHECK(saved->campaign->looseDetachments.at(0).card == 123);
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectUnknownHomeOfTransferredCompany", "[io][save][transfer-list]")
{
    rejectCompany([](auto & company) { company.company.home = 40; });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectInvalidTransferredCompanyCursor", "[io][save][transfer-list]")
{
    rejectCompany([](auto & company) { company.company.currentDetachmentSlot = 4; });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectMissingNextSerialInTransferList", "[io][save][transfer-list]")
{
    rejectCompany([](auto & company) { company.company.nextSerial = 0; });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectUnassignedSerialInTransferList", "[io][save][transfer-list]")
{
    const int serial = GENERATE(0, 2);
    rejectCompany([serial](auto & company) { company.detachments.at(0).serial = serial; });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectDuplicateSerialWithinTransferredCompany", "[io][save][transfer-list]")
{
    rejectCompany(
        [](auto & company)
        {
            company.company.detachments = 2;
            company.company.detachmentSlotMask = 3;
            company.company.nextSerial = 3;
            company.detachments.push_back(company.detachments.at(0));
        });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectEmptyDetachmentInTransferredCompany", "[io][save][transfer-list]")
{
    rejectCompany(
        [](auto & company)
        {
            auto & detachment = company.detachments.at(0);
            detachment.strength = 0;
            detachment.live = {};
        });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectUnknownExperienceInTransferredCompany", "[io][save][transfer-list]")
{
    rejectCompany([](auto & company) { company.detachments.at(0).experience = 3; });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectInconsistentDetachmentSlotMaskInTransferList", "[io][save][transfer-list]")
{
    rejectCompany([](auto & company) { company.company.detachmentSlotMask = 0; });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectEmptyLooseDetachment", "[io][save][transfer-list]")
{
    rejectLooseDetachment(
        [](auto & detachment)
        {
            detachment.strength = 0;
            detachment.live = {};
        });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectUnknownLooseDetachment", "[io][save][transfer-list]")
{
    rejectLooseDetachment([](auto & detachment) { detachment.card = 999; });
}

TEST_CASE_METHOD(Transfers, "LoadSlot_Should_RejectUnknownExperienceOnLooseDetachment", "[io][save][transfer-list]")
{
    rejectLooseDetachment([](auto & detachment) { detachment.experience = 3; });
}

TEST_CASE_METHOD(CampaignBattle, "LoadSlot_Should_RejectTooManyLooseDetachments", "[io][save][transfer-list]")
{
    checkCampaignDamage([](auto & campaign) { campaign.looseDetachments.resize(game_limits::transferListEntries + 1); },
                        "transfer list");
}

TEST_CASE_METHOD(Transfers, "CaptureSave_Should_RejectTruncatedTransferRecord", "[io][save][transfer-list]")
{
    session.transferList.records.front().bytes.pop_back();
    const auto saved = captureSave(*game, 1, "Transfers");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(Transfers, "CaptureSave_Should_RejectTruncatedCompanyNameInTransferList", "[io][save][transfer-list]")
{
    session.transferList.records.front().bytes = {3, 'A', 'B'};
    const auto saved = captureSave(*game, 1, "Transfers");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(CampaignBattle,
                 "StoreCompany_Should_LeaveListEmpty_If_ImportedCompanyIsTruncated",
                 "[io][save][transfer-list]")
{
    session.campaignRegiments.at(1).originals.front().bytes.pop_back();
    CHECK_FALSE(transfer_list::storeCompany(session, 0));
    CHECK(session.transferList.records.empty());
}

TEST_CASE_METHOD(CampaignBattle, "StoreCompany_Should_RejectCompanySlotOutsideRegiment", "[io][save][transfer-list]")
{
    CHECK_FALSE(transfer_list::storeCompany(session, 4));
    CHECK(session.transferList.records.empty());
}

TEST_CASE_METHOD(TransferListSave, "SaveSlot_Should_WriteBothCounts_If_TransferListAreEmpty", "[io][save][transfer-list]")
{
    CHECK(savedTransferList() == std::string(8, '\0'));
}

TEST_CASE_METHOD(TransferListSave, "SaveSlot_Should_CountOnlyCompaniesInFirstTransferList", "[io][save][transfer-list]")
{
    REQUIRE(transfer_list::storeCompany(session, 0));
    session.transferDetachments.count = 2;
    CHECK(savedTransferList().starts_with("\x01\0\0\0"sv));
}

TEST_CASE_METHOD(TransferListSave, "SaveSlot_Should_PreserveCompanyTransferOrder", "[io][save][transfer-list]")
{
    session.campaignRegiments.front().labels.at(2).front() = {'B'};
    REQUIRE(transfer_list::storeCompany(session, 2));
    REQUIRE(transfer_list::storeCompany(session, 0));
    const auto records = savedTransferList();
    CHECK(records.substr(4, 3) + records.substr(73, 7) == "\001B\0\003Red\002IV"sv);
}

TEST_CASE_METHOD(TransferListSave,
                 "SaveSlot_Should_KeepOriginalHome_If_RegimentMovesAfterTransfer",
                 "[io][save][transfer-list]")
{
    REQUIRE(transfer_list::storeCompany(session, 0));
    session.armies.front().roster.region = 22;
    CHECK(savedTransferList().at(76) == 17);
}

TEST_CASE_METHOD(TransferListSave, "SaveSlot_Should_RetainImportedCompanyPadding", "[io][save][transfer-list]")
{
    auto & original = session.campaignRegiments.front().originals.front();
    original.header = 2;
    original.bytes.resize(68);
    original.bytes.at(12) = 0xab;
    REQUIRE(transfer_list::storeCompany(session, 0));
    CHECK(savedTransferList().substr(16, 1) == "\xab"sv);
}

TEST_CASE_METHOD(TransferListSave, "SaveSlot_Should_DistinguishChildTailFromCompanyHome", "[io][save][transfer-list]")
{
    const DetachmentCard card{.key = 123, .count = 1};
    session.armies.front().cards.front() = &card;
    session.armies.front().detachmentSlots.front() = 1;
    auto & roster = session.armies.front().roster;
    roster.strength.front() = 1;
    roster.serial.front() = 1;
    roster.live.front() = 0x800000U;
    roster.tail.front() = 0xf1;
    REQUIRE(transfer_list::storeCompany(session, 0));
    session.armies.front().cards.front() = nullptr;
    CHECK(savedTransferList().substr(111, 1) == "\xf1"sv);
}

TEST_CASE_METHOD(TransferListSave, "SaveSlot_Should_KeepLooseDetachmentsInTransferOrder", "[io][save][transfer-list]")
{
    auto & loose = session.transferDetachments;
    loose.count = 2;
    loose.records.front().fill(0x5a);
    loose.records.at(1).fill(0x31);
    CHECK(savedTransferList().substr(8) == std::string(35, 'Z') + std::string(35, '1'));
}

TEST_CASE_METHOD(TransferListSave, "SaveSlot_Should_CountLooseDetachmentsSeparatelyFromCompanies", "[io][save][transfer-list]")
{
    REQUIRE(transfer_list::storeCompany(session, 0));
    session.transferDetachments.count = 2;
    CHECK(savedTransferList().substr(77, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(TransferListSave, "StoreCompany_Should_RejectTransfer_If_CompanyListIsFull", "[io][save][transfer-list]")
{
    session.transferList.records.resize(1000);
    CHECK_FALSE(transfer_list::storeCompany(session, 0));
}

TEST_CASE_METHOD(TransferListSave,
                 "SaveSlot_Should_KeepEveryTransferListEntry_If_ThereAreManyDetachments",
                 "[io][save][transfer-list]")
{
    auto & loose = session.transferDetachments;
    loose.count = 1000;
    loose.records.back().fill(0x31);
    CHECK(savedTransferList().substr(8 + (999 * 35), 35) == std::string(35, '1'));
}
