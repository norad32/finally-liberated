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

struct UnitSave : test_support::BattleSave
{
    UnitType type{.key = 101, .flags = 0x20U};
    const DetachmentCard card{.key = 123, .count = 1, .unitTypes = {&type}};
    Unit & unit = game->session.units.front();

    UnitSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).slots.front() = 1;
        session.count = 1;
        unit.unitType = &type;
        unit.side = 1;
        unit.position = {.x = 26, .y = 34, .facing = 20};
        unit.route.goal = unit.position;
    }

    [[nodiscard]] std::string savedUnit() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // A single vehicle without an extension, then selection and two empty lists.
        constexpr size_t headerBytes = 56;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= headerBytes + tailBytes);
        return data.substr(data.size() - headerBytes - tailBytes, headerBytes);
    }
};

} // namespace

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_KeepWeaponUsesSeparateFromSnapFireShots", "[io][save][unit]")
{
    unit.uses = 0x2112;
    unit.snapFireShots = 0x1001;
    CHECK(savedUnit().substr(10, 4) == "\x12\x21\x01\x10"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_KeepSignedFormationOffsets", "[io][save][unit]")
{
    unit.formation_x = -30;
    unit.formation_y = -3;
    CHECK(savedUnit().substr(16, 4) == "\xe2\xff\xfd\xff"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_KeepRouteGoal_If_NoRunsRemain", "[io][save][unit]")
{
    unit.route.goal = {.x = 35, .y = 36};
    CHECK(savedUnit().substr(20, 4) == "\x23\0\x24\0"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_PreserveUnusedRouteBytes", "[io][save][unit]")
{
    unit.route.runs.front() = {.length = 1, .direction = 4};
    unit.route.runs.back() = {.length = 254, .direction = 255};
    CHECK(savedUnit().substr(28, 16) == "\x01\x04\0\0\0\0\0\0\0\0\0\0\0\0\xfe\xff"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_WriteReplacementWeaponKey_If_LauncherIsEquipped", "[io][save][unit]")
{
    const Weapon missile{.key = 1072};
    type = {.key = 1106, .flags = 0x50U};
    unit.replacement = &missile;
    CHECK(savedUnit().substr(44, 4) == "\x30\x04\0\0"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_PreserveAutosave_If_LauncherHasNoReplacement", "[io][save][unit]")
{
    write("0.dat", "previous");
    type = {.key = 1106, .flags = 0x50U};
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_UseHeadingForStationaryVehicleFrame", "[io][save][unit]")
{
    CHECK(savedUnit().substr(48, 2) == "\x04\0"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_StoreFullUnitIdWithoutSelectionBias", "[io][save][unit]")
{
    unit.id = UnitId{0x87654321U};
    CHECK(savedUnit().substr(50, 4) == "\x21\x43\x65\x87"sv);
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_PreserveCloseCombatEngagementCount", "[io][save][unit]")
{
    unit.engagements = 3;
    CHECK(savedUnit().ends_with("\x03\0"sv));
}

TEST_CASE_METHOD(UnitSave, "SaveSlot_Should_RejectUnfinishedRoute_If_InQuickBattle", "[io][save][unit]")
{
    unit.route.count = 1;
    unit.route.runs.front() = {.length = 1, .direction = 4};
    unit.route.goal.y = 35;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}
