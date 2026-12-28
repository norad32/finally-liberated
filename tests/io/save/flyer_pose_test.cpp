#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct FlyerSave : test_support::BattleSave
{
    static constexpr unsigned strikeCraftFlag = 0x400000U;
    UnitType type{.key = 101, .flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};
    const DetachmentCard card{.key = 123, .count = 1, .unitTypes = {&type}};
    Unit & flyer = game->session.units.front();

    FlyerSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 1;
        session.count = 1;
        flyer.unitType = &type;
        flyer.armyIndex = 1;
        flyer.flags = unit_flag::flyer | strikeCraftFlag | unit_flag::destroyed;
        flyer.position = {.x = 0, .y = -2, .facing = 17};
        flyer.route.goal = flyer.position;
        flyer.altitude = 272;
    }

    void launch()
    {
        flyer.flags &= ~unit_flag::destroyed;
        flyer.position = {.x = 68, .y = 48, .facing = 22};
        flyer.route.goal = flyer.position;
        flyer.altitude = 256;
        game->session.battle->airStrikeUnit = &flyer;
        game->session.battle->noSelection = false;
        game->session.battle->airStrikeUsed = true;
    }

    [[nodiscard]] std::string savedFlyer() const
    {
        REQUIRE(store());
        // The 56-byte unit and altitude precede the selection and two empty lists.
        const auto data = read("0.dat");
        REQUIRE(data.size() >= 60 + 24);
        return data.substr(data.size() - 60 - 24, 60);
    }
};

} // namespace

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_KeepParkedAltitudeAboveCruise", "[io][save][flyer]")
{
    CHECK(savedFlyer().ends_with("\x10\x01\0\0"sv));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_WriteCruiseAltitude_If_AirStrikeIsActive", "[io][save][flyer]")
{
    launch();
    CHECK(savedFlyer().ends_with("\0\x01\0\0"sv));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_SaveReturnPoseIndependentlyOfFacing", "[io][save][flyer]")
{
    flyer.altitude = 256;
    flyer.recallFrame = 18;
    CHECK(savedFlyer().substr(48, 2) == "\x12\0"sv);
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_RejectParkedFlyer_If_OnMap", "[io][save][flyer]")
{
    flyer.position.y = 0;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_RejectFlyer_If_StrikeCraftFlagIsMissing", "[io][save][flyer]")
{
    flyer.flags &= ~strikeCraftFlag;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_KeepAltitudeOfLandSpeeder", "[io][save][flyer]")
{
    type.flags = unit_type_flag::flyer;
    flyer.flags = unit_flag::flyer;
    flyer.position = {.x = 68, .y = 48, .facing = 22};
    flyer.route.goal = flyer.position;
    flyer.altitude = 32;
    CHECK(savedFlyer().ends_with("\x20\0\0\0"sv));
}

TEST_CASE_METHOD(FlyerSave, "SaveSlot_Should_PreserveAutosave_If_FlyerIsNotTheAirStrikeUnit", "[io][save][flyer]")
{
    write("0.dat", "previous");
    launch();
    game->session.battle->airStrikeUnit = nullptr;
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
