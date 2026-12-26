#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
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
        session.armies.at(1).slots.front() = 1;
        session.count = 1;
        squad.unitType = &infantry;
        squad.side = 1;
        squad.flags = unit_flag::squad;
    }

    [[nodiscard]] std::string savedPose() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // The only squad immediately precedes the selection and empty field and casualty lists.
        constexpr size_t poseBytes = 46;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= poseBytes + tailBytes);
        return data.substr(data.size() - poseBytes - tailBytes, poseBytes);
    }
};

} // namespace

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_RepeatHorizontalSquadScatterInPlaceOfVertical", "[io][save][squad]")
{
    game->session.viewOf(squad).scatter = {{{-2, 1}, {1, 0}, {-1, 2}, {2, -1}, {0, 1}}};
    CHECK(savedPose().starts_with("\xfe\x01\xff\x02\0\xfe\x01\xff\x02\0"sv));
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_WriteSignedSquadCoordinatesByAxis", "[io][save][squad]")
{
    squad.squad_x.back() = -3;
    squad.squad_y.front() = 258;
    CHECK(savedPose().substr(18, 4) == "\xfd\xff\x02\x01"sv);
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_CountLeader_If_AllOtherMembersAreLost", "[io][save][squad]")
{
    squad.memberDelays.back() = 3;
    CHECK(savedPose().substr(30, 2) == "\x01\0"sv);
}

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_KeepGapsInSurvivingSquadMembers", "[io][save][squad]")
{
    squad.memberDelays = {2, 0, 0, 3, 1};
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

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_PreserveTransportBudgetBytes_If_OnFoot", "[io][save][squad]")
{
    squad.transportMovementBudget = -21;
    CHECK(savedPose().substr(42, 2) == "\xeb\xff"sv);
}
