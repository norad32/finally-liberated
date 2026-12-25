#include "fl/game.hpp"
#include "support/roster_save.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::RosterSave;

} // namespace

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_KeepCompanyGapsInRegimentMask", "[io][save][roster]")
{
    session.roster.front().mask = 9;
    session.companies.front() = 2;
    CHECK(savedRoster().substr(28, 4) == "\0\0\x09\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_LeaveStrategicGridEmpty_If_UnitsHaveDeployed", "[io][save][roster]")
{
    session.anchors.front().front() = {.x = 11, .y = 24, .facing = 2};
    CHECK(savedRoster().substr(34, 16) == "\0\0\0\0\xfe\xff\xff\xff\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_OmitComputerRoster_If_QuickBattleIsSinglePlayer", "[io][save][roster]")
{
    CHECK(savedRoster().substr(4130, 12) == "\0\0\0\0\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_KeepBothImportedRosters_If_PlayingHotseat", "[io][save][roster]")
{
    const std::array<uint8_t, 3> first{11, 0, 17};
    const std::array<uint8_t, 2> second{13, 14};
    session.hotseat = true;
    session.saved_army = {.p = first.data(), .left = first.size()};
    session.second_army = {.p = second.data(), .left = second.size()};
    CHECK(savedRoster().starts_with("\x0b\0\x11\x01\0\0\0\x0d\x0e\0\0\0\0\0\0\0\0"sv));
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_UpdateRegionAndActions_If_RegimentWasImported", "[io][save][roster]")
{
    useCampaignForce();
    std::array<uint8_t, 4130> source{};
    source.at(32) = 8;
    source.at(33) = 1;
    force.source = {.p = source.data(), .left = source.size()};
    force.roster.region = 34;
    force.actions = 0;
    CHECK(savedRoster().substr(32, 2) == "\x22\0"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_PreserveImportedDeploymentGrid", "[io][save][roster]")
{
    useCampaignForce();
    std::array<uint8_t, 4130> source{};
    source.back() = 0xf3;
    force.source = {.p = source.data(), .left = source.size()};
    CHECK(savedRoster().substr(4129, 1) == "\xf3"sv);
}

TEST_CASE_METHOD(RosterSave, "SaveSlot_Should_PreserveAutosave_If_ImportedRegimentIsShort", "[io][save][roster]")
{
    useCampaignForce();
    write("0.dat", "previous");
    const std::array<uint8_t, 4129> source{};
    force.source = {.p = source.data(), .left = source.size()};
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
