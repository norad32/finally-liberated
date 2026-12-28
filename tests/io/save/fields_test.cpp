#include "fl/battle/battle_activity.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/fields.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <new>
#include <ranges>
#include <span>

namespace
{

// One version-1090 Vortex record, including the field count. The two
// 25-cell snapshots have one nonzero terrain and height sample each.
constexpr auto vortexRecord = []
{
    std::array<uint8_t, 226> bytes{};
    bytes.at(0) = 1;
    bytes.at(4) = 0xd8;
    bytes.at(5) = 0x03;
    bytes.at(12) = 7;
    bytes.at(208) = 15;
    bytes.at(216) = 3;
    bytes.at(218) = 0xff;
    bytes.at(219) = 0xff;
    bytes.at(220) = 5;
    bytes.at(224) = 0x2d;
    bytes.at(225) = 0x04;
    return bytes;
}();

struct FieldLoad
{
    Weapon vortex{.key = 1069, .flags = weapon_flag::specialClass | 4U};
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    FieldLoad()
    {
        REQUIRE(game);
        game->catalogue.weapons = &vortex;
        game->catalogue.weapon_count = 1;
        auto & session = game->session;
        session.battle = std::make_unique<Battle>();
        session.battle->timing.vortex.front().count = 1;
        session.map.width = 8;
        session.map.height = 8;
        session.map.cells.allocate(64);
        REQUIRE(session.map.cells);
    }

    [[nodiscard]] bool load(std::span<const uint8_t> bytes) const
    {
        Reader reader{.p = bytes.data(), .left = bytes.size()};
        return save_io::loadPulses(game.get(), &reader, BattleActivity::PulsesActive);
    }
};

} // namespace

TEST_CASE("SaveFields_Should_EncodeZeroCount_If_NoFieldsAreActive", "[io][save][fields]")
{
    const auto battle = std::make_unique<Battle>();
    const auto bytes = save_io::savePulses(*battle);

    CHECK(std::ranges::equal(bytes, std::array<uint8_t, 4>{}));
}

TEST_CASE("SaveFields_Should_IncludeRadiusAndDirection_If_FieldIsPulsa", "[io][save][fields]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    const auto battle = std::make_unique<Battle>();
    battle->pulseCount = 1;
    battle->pulses.front() = {
        .weapon = &pulsa,
        .radius = 2,
        .direction = 6,
        .marked = true,
        .stage = MovingBarrageStage::Dormant,
    };

    const auto bytes = save_io::savePulses(*battle);
    REQUIRE(bytes.size() == 234);
    constexpr std::array<uint8_t, 10> tail{2, 0, 0, 0, 6, 0, 0, 0, 0x1c, 0x04};
    CHECK(std::ranges::equal(bytes | std::views::drop(bytes.size() - tail.size()), tail));
}

TEST_CASE("SaveFields_Should_RejectField_If_ImpactIsStillInProgress", "[io][save][fields]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    const auto battle = std::make_unique<Battle>();
    battle->pulseCount = 1;
    battle->pulses.front() = {.weapon = &pulsa, .stage = MovingBarrageStage::Expanding};

    CHECK(save_io::savePulses(*battle).empty());
}

TEST_CASE_METHOD(FieldLoad, "LoadFields_Should_PreserveVortexBytesOnResave", "[io][save][fields]")
{
    REQUIRE(load(vortexRecord));
    const auto bytes = save_io::savePulses(*game->session.battle);

    CHECK(std::ranges::equal(bytes, vortexRecord));
}

TEST_CASE_METHOD(FieldLoad, "LoadFields_Should_PreserveMixedFieldOrderAndSnapshotsOnResave", "[io][save][roundtrip]")
{
    std::array<Weapon, 2> weapons{Weapon{.key = 1052, .flags = weapon_flag::specialClass}, vortex};
    game->catalogue.weapons = weapons.data();
    game->catalogue.weapon_count = weapons.size();
    game->session.battle->timing.pulse.front().count = 1;
    const auto original = std::make_unique<Battle>();
    original->pulseCount = 2;
    auto & field = original->pulses.front();
    field.weapon = &weapons.front();
    field.centre = {.x = 3, .y = -1};
    field.owner = 1;
    field.radius = 2;
    field.direction = 6;
    field.marked = true;
    field.snapshot.height.back() = 5;
    field.stage = MovingBarrageStage::Dormant;
    auto & second = original->pulses.at(1);
    second.weapon = &weapons.back();
    second.centre = {.x = 6, .y = 1};
    second.vortex = true;
    second.snapshot.terrain.front() = 3;
    second.stage = MovingBarrageStage::Dormant;

    const auto saved = save_io::savePulses(*original);
    REQUIRE(saved.size() == 456);
    REQUIRE(load(saved));
    const auto restored = save_io::savePulses(*game->session.battle);
    CHECK(std::ranges::equal(restored, saved));
}

TEST_CASE_METHOD(FieldLoad, "LoadFields_Should_RejectRecord_If_WeaponKeyIsTruncated", "[io][save][fields]")
{
    CHECK_FALSE(load(std::span{vortexRecord}.first(vortexRecord.size() - 1)));
}

TEST_CASE_METHOD(FieldLoad, "LoadFields_Should_RejectRecord_If_TerrainIsOutOfRange", "[io][save][fields]")
{
    auto bytes = vortexRecord;
    bytes.at(12) = 8;

    CHECK_FALSE(load(bytes));
}
