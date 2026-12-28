#include "fl/campaign/forces.hpp"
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
struct ForceRecord
{
    DetachmentCard card{.key = 0x1234, .count = 3};
    Catalogue catalogue{.detachmentCards = &card, .detachmentCardCount = 1};
    std::array<uint8_t, 4130> regiment{'F', 'o', 'x'};
    std::array<uint8_t, 66> company{};
    std::array<uint8_t, 35> first{2, 3, 'R', 'e', 'd'};
    std::array<uint8_t, 35> second{1, 5, 'B', 'l', 'u', 'e'};
    std::vector<uint8_t> bytes;
    Reader reader{};
    CampaignForce force{};

    ForceRecord()
    {
        regiment.at(25) = 1; // Vacant company cursor.
        regiment.at(26) = 1;
        regiment.at(30) = 0x04;
        regiment.at(32) = 0xff; // Garrison template; the caller supplies the region.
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
        return readForce(&force, &reader, &catalogue);
    }
};

} // namespace

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_KeepVacantCompanyCursor", "[campaign][forces]")
{
    REQUIRE(decode());
    CHECK(force.roster.currentCompany == 1);
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_AssignLabelsToPresentCompany_If_CursorIsVacant", "[campaign][forces]")
{
    REQUIRE(decode());
    CHECK(std::string_view{force.labels.at(2).back().data()} == "Ash");
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_PreserveGarrisonTemplateRegion", "[campaign][forces]")
{
    REQUIRE(decode());
    CHECK(force.roster.region == 0xff);
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_PreserveSparseDetachmentSlots", "[campaign][forces]")
{
    REQUIRE(decode());
    CHECK(std::array{force.slots.front(), force.slots.at(1)} == std::array{2, 4});
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_LeaveFollowingRecordUnread", "[campaign][forces]")
{
    REQUIRE(decode());
    CHECK(byte(&reader) == 0xe7);
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_RejectDuplicateSerialWithinCompany", "[campaign][forces]")
{
    second.at(1) = first.at(1);
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_RejectSerialReservedForNextDetachment", "[campaign][forces]")
{
    second.at(1) = 7;
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_RejectDetachmentWithoutSurvivors", "[campaign][forces]")
{
    second.at(26) = 0;
    second.at(27) = 0;
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_RejectMultipleActions", "[campaign][forces]")
{
    regiment.at(33) = 2;
    CHECK_FALSE(decode());
}

TEST_CASE_METHOD(ForceRecord, "ReadForce_Should_RejectUnknownDetachmentCard", "[campaign][forces]")
{
    catalogue.detachmentCardCount = 0;
    CHECK_FALSE(decode());
}
