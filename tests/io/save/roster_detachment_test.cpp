#include "fl/battle/battlefield.hpp"
#include "fl/io/catalogue.hpp"
#include "support/roster_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct RosterDetachmentSave : test_support::RosterSave
{
    const UnitType type{.key = 102};
    const DetachmentCard card{.key = 0x1234, .experience = 2, .count = 3, .unitTypes = {&type, &type, &type}};

    RosterDetachmentSave()
    {
        useCampaignRegiment();
        campaignRegiment.cards.front() = &card;
        campaignRegiment.detachmentSlots.front() = 2;
        campaignRegiment.roster.strength.front() = 2;
        campaignRegiment.roster.live.front() = 0xa00000U;
    }

    [[nodiscard]] std::string savedCard() const
    {
        // Two empty company labels, or a single digit and an empty label.
        const auto offset = session.flags == session_flag::quickBattle ? 4199 : 4198;
        return savedRoster().substr(offset, 35);
    }
};

} // namespace

TEST_CASE_METHOD(RosterDetachmentSave, "SaveSlot_Should_WriteSurvivorMaskHighByteFirst", "[io][save][roster]")
{
    CHECK(savedCard().substr(27, 3) == "\xa0\0\0"sv);
}

TEST_CASE_METHOD(RosterDetachmentSave, "SaveSlot_Should_WriteRosterCardKeyLowByteFirst", "[io][save][roster]")
{
    CHECK(savedCard().substr(30, 2) == "\x34\x12"sv);
}

TEST_CASE_METHOD(RosterDetachmentSave, "SaveSlot_Should_KeepReducedStrengthInCampaignRoster", "[io][save][roster]")
{
    CHECK(savedCard().at(26) == 2);
}

TEST_CASE_METHOD(RosterDetachmentSave, "SaveSlot_Should_KeepRosterNameBytesAfterTerminator", "[io][save][roster]")
{
    campaignRegiment.roster.detachmentCommanders.front().at(23) = 'Q';
    CHECK(savedCard().at(25) == 'Q');
}

TEST_CASE_METHOD(RosterDetachmentSave, "SaveSlot_Should_PreserveDetachmentStatusBytes", "[io][save][roster]")
{
    campaignRegiment.roster.status.front() = 1;
    campaignRegiment.roster.hasMissingUnits.front() = 2;
    campaignRegiment.roster.tail.front() = 0xee;
    CHECK(savedCard().ends_with("\x01\x02\xee"sv));
}

TEST_CASE_METHOD(RosterDetachmentSave, "SaveSlot_Should_UseCardExperience_If_QuickBattle", "[io][save][roster]")
{
    session.flags = session_flag::quickBattle;
    session.campaignRegimentCount = 0;
    session.armies.front().roster.mask = 1;
    session.armies.front().cards.front() = &card;
    session.armies.front().detachmentSlots.front() = 1;
    session.armies.front().detachmentFlags.front() = 0x40U;
    CHECK(savedCard().front() == 2);
}

TEST_CASE_METHOD(RosterDetachmentSave, "SaveSlot_Should_UseOneBasedRosterPositionForPresetSerial", "[io][save][roster]")
{
    useOpeningBattle();
    session.campaignRegimentCount = 0;
    session.armies.front().companies = 0;
    session.armies.front().cards.at(2) = &card;
    session.armies.front().detachmentSlots.at(2) = 1;
    CHECK(savedCard().at(1) == 3);
}
