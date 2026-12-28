#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct AircraftSave : test_support::BattleSave
{
    static constexpr unsigned strikeFlag = 0x400000U;
    UnitType type{.key = 101, .flags = unit_type_flag::aircraft | unit_type_flag::strikeCraft};
    const DetachmentCard card{.key = 123, .count = 1, .unitTypes = {&type}};
    Unit & aircraft = game->session.units.front();

    AircraftSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).slots.front() = 1;
        session.count = 1;
        aircraft.unitType = &type;
        aircraft.side = 1;
        aircraft.flags = unit_flag::aircraft | strikeFlag | unit_flag::destroyed;
        aircraft.position = {.x = 0, .y = -2, .facing = 17};
        aircraft.route.goal = aircraft.position;
        aircraft.altitude = 272;
    }

    void launch()
    {
        aircraft.flags &= ~unit_flag::destroyed;
        aircraft.position = {.x = 68, .y = 48, .facing = 22};
        aircraft.route.goal = aircraft.position;
        aircraft.altitude = 256;
        game->session.battle->sortie = &aircraft;
        game->session.battle->noSelection = false;
        game->session.battle->strikeUsed = true;
    }

    [[nodiscard]] std::string savedAircraft() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        // The 56-byte unit and altitude precede the selection and two empty lists.
        const auto data = read("0.dat");
        REQUIRE(data.size() >= 60 + 24);
        return data.substr(data.size() - 60 - 24, 60);
    }
};

} // namespace

TEST_CASE_METHOD(AircraftSave, "SaveSlot_Should_KeepParkedAltitudeAboveCruise", "[io][save][aircraft]")
{
    CHECK(savedAircraft().ends_with("\x10\x01\0\0"sv));
}

TEST_CASE_METHOD(AircraftSave, "SaveSlot_Should_WriteCruiseAltitude_If_SortieIsActive", "[io][save][aircraft]")
{
    launch();
    CHECK(savedAircraft().ends_with("\0\x01\0\0"sv));
}

TEST_CASE_METHOD(AircraftSave, "SaveSlot_Should_SaveReturnPoseIndependentlyOfFacing", "[io][save][aircraft]")
{
    aircraft.altitude = 256;
    aircraft.recallFrame = 18;
    CHECK(savedAircraft().substr(48, 2) == "\x12\0"sv);
}

TEST_CASE_METHOD(AircraftSave, "SaveSlot_Should_RejectParkedAircraft_If_OnMap", "[io][save][aircraft]")
{
    aircraft.position.y = 0;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(AircraftSave, "SaveSlot_Should_RejectAircraft_If_StrikeFlagIsMissing", "[io][save][aircraft]")
{
    aircraft.flags &= ~strikeFlag;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(AircraftSave, "SaveSlot_Should_KeepAltitudeOfLandSpeeder", "[io][save][aircraft]")
{
    type.flags = unit_type_flag::aircraft;
    aircraft.flags = unit_flag::aircraft;
    aircraft.position = {.x = 68, .y = 48, .facing = 22};
    aircraft.route.goal = aircraft.position;
    aircraft.altitude = 32;
    CHECK(savedAircraft().ends_with("\x20\0\0\0"sv));
}

TEST_CASE_METHOD(AircraftSave, "SaveSlot_Should_PreserveAutosave_If_AirborneUnitIsNotCurrentSortie", "[io][save][aircraft]")
{
    write("0.dat", "previous");
    launch();
    game->session.battle->sortie = nullptr;
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
