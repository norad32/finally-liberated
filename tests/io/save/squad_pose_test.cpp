#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct SquadSave : test_support::BattleSave
{
    const UnitType infantry{.key = 101, .flags = unit_type_flag::infantry};
    const DetachmentCard card{.key = 123, .count = 1, .unitTypes = {&infantry}};
    Unit & squad = game->session.units.front();

    SquadSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 1;
        session.count = 1;
        squad.unitType = &infantry;
        squad.armyIndex = 1;
        squad.flags = unit_flag::squad;
    }

    [[nodiscard]] std::string savedPose() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // The only squad immediately precedes the selection and empty field and loss lists.
        constexpr size_t poseBytes = 46;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= poseBytes + tailBytes);
        return data.substr(data.size() - poseBytes - tailBytes, poseBytes);
    }
};

} // namespace

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_RepeatHorizontalMemberOffsetsInPlaceOfVertical", "[io][save][squad]")
{
    squad.memberOffsets = {{{-2, 1}, {1, 0}, {-1, 2}, {2, -1}, {0, 1}}};
    CHECK(savedPose().starts_with("\xfe\x01\xff\x02\0\xfe\x01\xff\x02\0"sv));
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_WriteSignedSquadCoordinatesByAxis", "[io][save][squad]")
{
    squad.squadX.back() = -3;
    squad.squadY.front() = 258;
    CHECK(savedPose().substr(18, 4) == "\xfd\xff\x02\x01"sv);
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_CountSquadLeader_If_AllOtherSquadMembersAreLost", "[io][save][squad]")
{
    squad.squadMemberDelays.back() = 3;
    CHECK(savedPose().substr(30, 2) == "\x01\0"sv);
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_KeepGapsInSurvivingSquadMembers", "[io][save][squad]")
{
    squad.squadMemberDelays = {2, 0, 0, 3, 1};
    CHECK(savedPose().ends_with("\x0f\xf0"sv));
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_WriteZeroTransportLink_If_OnFoot", "[io][save][squad]")
{
    CHECK(savedPose().substr(38, 4) == "\0\0\0\0"sv);
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_WriteOneTransportLink_If_CarrierIdIsZero", "[io][save][squad]")
{
    squad.flags |= unit_flag::embarked;
    squad.transportId = UnitId{0};
    CHECK(savedPose().substr(38, 4) == "\x01\0\0\0"sv);
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_PreserveInitialTransportMovementPointsBytes_If_OnFoot", "[io][save][squad]")
{
    squad.initialTransportMovementPoints = -21;
    CHECK(savedPose().substr(42, 2) == "\xeb\xff"sv);
}
