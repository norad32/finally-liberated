#include "fl/campaign/regiments.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string_view>
#include <vector>

namespace
{

// Synthetic version-1090 regiment. The third company has detachments in
// slots two and four. Both editor cursors point at vacant slots.
struct CampaignRegimentRecord
{
    DetachmentCard card{.key = 0x1234, .count = 3};
    Catalogue catalogue{.detachmentCards = &card, .detachmentCardCount = 1};
    std::array<uint8_t, 4130> regiment{'F', 'o', 'x'};
    std::array<uint8_t, 66> company{};
    std::array<uint8_t, 35> first{2, 3, 'R', 'e', 'd'};
    std::array<uint8_t, 35> second{1, 5, 'B', 'l', 'u', 'e'};
    std::vector<uint8_t> bytes;
    Reader reader{};
    CampaignRegiment campaignRegiment{};

    CampaignRegimentRecord()
    {
        regiment.at(25) = 1; // Vacant company cursor.
        regiment.at(26) = 1;
        regiment.at(30) = 0x04;
        regiment.at(32) = 0xff; // Reward regiment template; the caller supplies the region.
        regiment.at(33) = 1;
        company.at(26) = 2;
        company.at(29) = 0x0a;
        company.at(63) = 7; // Next detachment serial.
        first.at(26) = 2;
        first.at(27) = 0xa0; // First and third units survived.
        second.at(26) = 1;
        second.at(27) = 0x40;
        first.at(30) = second.at(30) = 0x34;
        first.at(31) = second.at(31) = 0x12;
    }

    bool decode()
    {
        bytes.assign(regiment.begin(), regiment.end());
        bytes.insert(bytes.end(), {2, 'I', 'V', 3, 'A', 's', 'h'});
        bytes.append_range(company);
        bytes.append_range(first);
        bytes.append_range(second);
        bytes.push_back(0xe7); // First byte of the next record.
        reader = {.p = bytes.data(), .left = bytes.size()};
        return readCampaignRegiment(&campaignRegiment, &reader, &catalogue);
    }
};

} // namespace

TEST_CASE_METHOD(CampaignRegimentRecord, "ReadCampaignRegiment_Should_KeepVacantCompanyCursor", "[campaign][regiments]")
{
    REQUIRE(decode());
    CHECK(campaignRegiment.roster.currentCompany == 1);
}

TEST_CASE_METHOD(CampaignRegimentRecord,
                 "ReadCampaignRegiment_Should_AssignLabelsToPresentCompany_If_CursorIsVacant",
                 "[campaign][regiments]")
{
    REQUIRE(decode());
    CHECK(std::string_view{campaignRegiment.labels.at(2).back().data()} == "Ash");
}

TEST_CASE_METHOD(CampaignRegimentRecord,
                 "ReadCampaignRegiment_Should_PreserveRewardRegimentTemplateRegion",
                 "[campaign][regiments]")
{
    REQUIRE(decode());
    CHECK(campaignRegiment.roster.region == 0xff);
}

TEST_CASE_METHOD(CampaignRegimentRecord, "ReadCampaignRegiment_Should_PreserveSparseDetachmentSlots", "[campaign][regiments]")
{
    REQUIRE(decode());
    CHECK(std::array{campaignRegiment.detachmentSlots.front(), campaignRegiment.detachmentSlots.at(1)} == std::array{2, 4});
}

TEST_CASE_METHOD(CampaignRegimentRecord, "ReadCampaignRegiment_Should_LeaveFollowingRecordUnread", "[campaign][regiments]")
{
    REQUIRE(decode());
    CHECK(byte(&reader) == 0xe7);
}

TEST_CASE_METHOD(CampaignRegimentRecord,
                 "ReadCampaignRegiment_Should_RejectDuplicateSerialWithinCompany",
                 "[campaign][regiments]")
{
    second.at(1) = first.at(1);
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(CampaignRegimentRecord,
                 "ReadCampaignRegiment_Should_RejectSerialReservedForNextDetachment",
                 "[campaign][regiments]")
{
    second.at(1) = 7;
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(CampaignRegimentRecord,
                 "ReadCampaignRegiment_Should_RejectDetachmentWithoutSurvivors",
                 "[campaign][regiments]")
{
    second.at(26) = 0;
    second.at(27) = 0;
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(CampaignRegimentRecord, "ReadCampaignRegiment_Should_RejectMultipleActions", "[campaign][regiments]")
{
    regiment.at(33) = 2;
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(CampaignRegimentRecord, "ReadCampaignRegiment_Should_RejectUnknownDetachmentCard", "[campaign][regiments]")
{
    catalogue.detachmentCardCount = 0;
    CHECK_FALSE(decode());
}
