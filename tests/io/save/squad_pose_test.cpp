#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct BikeSave : test_support::EditedBattle
{
    BikeSave()
    {
        type.key = 3;
        type.flags = 0x80U;
        for (auto & unit : game->session.allUnits())
        {
            unit.flags |= unit_flag::squad;
            unit.squadMemberDelays.front() = 1;
        }

        writeBikeSprites();
    }
};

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

TEST_CASE_METHOD(BikeSave, "LoadSlot_Should_RemoveEntrenchmentFromBikeSquad", "[io][save][squad]")
{
    const int pose = GENERATE(board::entrenchedPose, board::entrenched);
    const auto repairs = load([pose](auto & battle) { unitOf(battle, 0).unit.frame = pose; });
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"army 1, detachment 1, unit 1: a pair of squad members was entrenched"});
    CHECK_FALSE(game->session.units.front().entrenching);
    CHECK_FALSE(game->session.units.front().entrenched);
}

TEST_CASE_METHOD(BikeSave, "LoadSlot_Should_IgnoreExtraSurvivorsInBikeSquad", "[io][save][squad]")
{
    const auto repairs = load(
        [](auto & battle)
        {
            auto & pair = *unitOf(battle, 0).squad;
            pair.squadMembers = 0xffff;
            pair.live = 5;
        });
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"army 1, detachment 1, unit 1: squad members 5 instead of 2"});
    CHECK(game->session.units.front().isAlive(0));
    CHECK_FALSE(game->session.units.front().isAlive(1));
}

TEST_CASE_METHOD(BikeSave, "LoadSlot_Should_KeepSquadFacing_If_SquadMembersAreRotating", "[io][save][squad]")
{
    REQUIRE(load(
        [](auto & battle)
        {
            auto & unit = unitOf(battle, 0).unit;
            unit.facing = board::withFacing(board::advancing, 2);
            unit.frame = 3;
        }));
    const auto & squad = game->session.units.front();
    CHECK(board::facing(squad.position.facing) == 2);
    CHECK(squad.route.rotating);
    CHECK(squad.route.facing == 3);
}

TEST_CASE_METHOD(BikeSave, "LoadSlot_Should_LeaveBikeSquadAtRestBetweenSteps", "[io][save][squad]")
{
    REQUIRE(load(
        [](auto & battle)
        {
            auto & unit = unitOf(battle, 0).unit;
            unit.facing = board::withFacing(board::advancing, 2);
            unit.frame = board::standing(3);
        }));
    CHECK_FALSE(game->session.units.front().route.rotating);
    CHECK_FALSE(game->session.units.front().route.active);
}

TEST_CASE_METHOD(BikeSave, "LoadSlot_Should_ClearSelection_If_BikeSquadIsEmbarked", "[io][save][squad]")
{
    auto & session = game->session;
    UnitType transportType{.key = 1, .cost = 100, .flags = unit_type_flag::vehicle | unit_type_flag::transport};
    transportType.transportCapacity = 1;
    cards.back().unitTypes.front() = &transportType;
    auto & army = session.armies.front();
    army.cards.at(1) = &cards.back();
    army.detachmentSlots.at(1) = army.roster.serial.at(1) = 2;
    army.baseline.at(1) = 100;
    auto & transport = session.units.at(session.count++);
    transport.unitType = &transportType;
    transport.detachment = 1;
    transport.id = UnitId{25};
    transport.position = transport.route.goal = session.units.front().position;
    auto & squad = session.units.front();
    squad.flags |= unit_flag::embarked;
    squad.transportId = transport.id;

    REQUIRE(load([](auto & battle) { battle.selection.selected = 18; }));
    CHECK(session.units.front().transportId == UnitId{25});
    CHECK(session.battle->noSelection);
}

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

TEST_CASE_METHOD(SquadSave, "SaveSlot_Should_WriteOneTransportLink_If_TransportIdIsZero", "[io][save][squad]")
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
