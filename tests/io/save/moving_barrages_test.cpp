#include "fl/battle/battle_activity.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/moving_barrages.hpp"
#include "fl/io/save/save_game.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <new>
#include <ranges>
#include <span>
#include <vector>

namespace
{

// One version-1090 Vortex record, including the moving barrage count. The two
// 25-tile snapshots have one nonzero terrain and height sample each.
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

struct MovingBarrageLoad
{
    Weapon vortex{.key = 1069, .flags = weapon_flag::specialClass | 4U};
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};

    MovingBarrageLoad()
    {
        REQUIRE(game);
        game->catalogue.weapons = &vortex;
        game->catalogue.weapon_count = 1;
        auto & session = game->session;
        session.battle = std::make_unique<Battle>();
        session.battle->timing.vortex.front().count = 1;
        session.map.width = 8;
        session.map.height = 8;
        session.map.tiles.allocate(64);
        REQUIRE(session.map.tiles);
    }

    [[nodiscard]] bool load(std::span<const uint8_t> bytes) const
    {
        Reader reader{.p = bytes.data(), .left = bytes.size()};
        return save_io::loadMovingBarrages(game.get(), &reader, BattleActivity::MovingBarrages);
    }

    [[nodiscard]] bool loadRecords(const std::vector<save_io::SavedMovingBarrage> & records) const
    {
        std::vector<uint8_t> bytes;
        save_io::RecordWriter writer{bytes};
        writer.counted<uint32_t>(records);
        return load(bytes);
    }
};

struct PulsaLoad : MovingBarrageLoad
{
    Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    save_io::SavedMovingBarrage saved;

    PulsaLoad()
    {
        game->catalogue.weapons = &pulsa;
        game->session.battle->timing.movingBarrage.front().count = 1;
        saved.movingBarrage = {.page = 988, .marked = 1, .x = 3, .y = 1};
        saved.motion.emplace().radius = 2;
        saved.weapon = 1052;
    }
};

} // namespace

TEST_CASE("SaveMovingBarrages_Should_EncodeZeroCount_If_NoMovingBarragesAreActive", "[io][save][moving-barrages]")
{
    const auto battle = std::make_unique<Battle>();
    const auto bytes = save_io::saveMovingBarrages(*battle);

    CHECK(std::ranges::equal(bytes, std::array<uint8_t, 4>{}));
}

TEST_CASE("SaveMovingBarrages_Should_IncludeRadiusAndDirection_If_MovingBarrageIsPulsa", "[io][save][moving-barrages]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    const auto battle = std::make_unique<Battle>();
    battle->movingBarrageCount = 1;
    battle->movingBarrages.front() = {
        .weapon = &pulsa,
        .radius = 2,
        .direction = 6,
        .marked = true,
        .stage = MovingBarrageStage::Dormant,
    };

    const auto bytes = save_io::saveMovingBarrages(*battle);
    REQUIRE(bytes.size() == 234);
    constexpr std::array<uint8_t, 10> tail{2, 0, 0, 0, 6, 0, 0, 0, 0x1c, 0x04};
    CHECK(std::ranges::equal(bytes | std::views::drop(bytes.size() - tail.size()), tail));
}

TEST_CASE("SaveMovingBarrages_Should_RejectMovingBarrage_If_ImpactIsStillInProgress", "[io][save][moving-barrages]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass};
    const auto battle = std::make_unique<Battle>();
    battle->movingBarrageCount = 1;
    battle->movingBarrages.front() = {.weapon = &pulsa, .stage = MovingBarrageStage::Expanding};

    CHECK(save_io::saveMovingBarrages(*battle).empty());
}

TEST_CASE_METHOD(MovingBarrageLoad, "LoadMovingBarrages_Should_PreserveVortexBytesOnResave", "[io][save][moving-barrages]")
{
    REQUIRE(load(vortexRecord));
    const auto bytes = save_io::saveMovingBarrages(*game->session.battle);

    CHECK(std::ranges::equal(bytes, vortexRecord));
}

TEST_CASE_METHOD(MovingBarrageLoad,
                 "LoadMovingBarrages_Should_PreserveMixedMovingBarrageOrderAndSnapshotsOnResave",
                 "[io][save][roundtrip]")
{
    std::array<Weapon, 2> weapons{Weapon{.key = 1052, .flags = weapon_flag::specialClass}, vortex};
    game->catalogue.weapons = weapons.data();
    game->catalogue.weapon_count = weapons.size();
    game->session.battle->timing.movingBarrage.front().count = 1;
    const auto original = std::make_unique<Battle>();
    original->movingBarrageCount = 2;
    auto & barrage = original->movingBarrages.front();
    barrage.weapon = &weapons.front();
    barrage.centre = {.x = 3, .y = -1};
    barrage.owner = 1;
    barrage.radius = 2;
    barrage.direction = 6;
    barrage.marked = true;
    barrage.snapshot.height.back() = 5;
    barrage.stage = MovingBarrageStage::Dormant;
    auto & second = original->movingBarrages.at(1);
    second.weapon = &weapons.back();
    second.centre = {.x = 6, .y = 1};
    second.vortex = true;
    second.snapshot.terrain.front() = 3;
    second.stage = MovingBarrageStage::Dormant;

    const auto saved = save_io::saveMovingBarrages(*original);
    REQUIRE(saved.size() == 456);
    REQUIRE(load(saved));
    const auto restored = save_io::saveMovingBarrages(*game->session.battle);
    CHECK(std::ranges::equal(restored, saved));
}

TEST_CASE_METHOD(MovingBarrageLoad,
                 "LoadMovingBarrages_Should_RejectRecord_If_WeaponKeyIsTruncated",
                 "[io][save][moving-barrages]")
{
    CHECK_FALSE(load(std::span{vortexRecord}.first(vortexRecord.size() - 1)));
}

TEST_CASE_METHOD(MovingBarrageLoad,
                 "LoadMovingBarrages_Should_RejectRecord_If_TerrainIsOutOfRange",
                 "[io][save][moving-barrages]")
{
    auto bytes = vortexRecord;
    bytes.at(12) = 8;

    CHECK_FALSE(load(bytes));
}

TEST_CASE_METHOD(MovingBarrageLoad, "LoadMovingBarrages_Should_RejectHeightAboveFifteen", "[io][save][moving-barrages]")
{
    auto bytes = vortexRecord;
    bytes.at(208) = 16;
    CHECK_FALSE(load(bytes));
}

TEST_CASE_METHOD(MovingBarrageLoad, "LoadMovingBarrages_Should_RejectVortexWithoutAnimation", "[io][save][moving-barrages]")
{
    game->session.battle->timing.vortex.front().count = 0;
    CHECK_FALSE(load(vortexRecord));
}

TEST_CASE_METHOD(MovingBarrageLoad, "LoadMovingBarrages_Should_RejectVortexAfterLastStage", "[io][save][moving-barrages]")
{
    auto bytes = vortexRecord;
    bytes.at(220) = 6;
    CHECK_FALSE(load(bytes));
}

TEST_CASE_METHOD(MovingBarrageLoad, "LoadMovingBarrages_Should_RejectVortexWithPulsaWeapon", "[io][save][moving-barrages]")
{
    vortex.flags = weapon_flag::specialClass;
    CHECK_FALSE(load(vortexRecord));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectTooManyBarrages", "[io][save][moving-barrages]")
{
    CHECK_FALSE(loadRecords(std::vector(game_limits::maxUnits + 1, saved)));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectUnknownOwner", "[io][save][moving-barrages]")
{
    saved.movingBarrage.owner = GENERATE(-1, 4);
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectUnmarkedPulsa", "[io][save][moving-barrages]")
{
    saved.movingBarrage.marked = 0;
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectCentreOutsideMap", "[io][save][moving-barrages]")
{
    saved.movingBarrage.x = 8;
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectUnknownWeapon", "[io][save][moving-barrages]")
{
    saved.weapon = 999;
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectPulsaWithVortexWeapon", "[io][save][moving-barrages]")
{
    pulsa.flags = vortex.flags;
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectPulsaWithWrongRadius", "[io][save][moving-barrages]")
{
    saved.motion->radius = GENERATE(1, 3);
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectPulsaWithInvalidDirection", "[io][save][moving-barrages]")
{
    saved.motion->direction = GENERATE(-1, 8);
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectPulsaOutsideStageRange", "[io][save][moving-barrages]")
{
    saved.movingBarrage.state = GENERATE(-1, 5);
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectPulsaWithoutAnimation", "[io][save][moving-barrages]")
{
    game->session.battle->timing.movingBarrage.front().count = 0;
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_RejectUnknownSpritePage", "[io][save][moving-barrages]")
{
    saved.movingBarrage.page = 987;
    CHECK_FALSE(loadRecords({saved}));
}

TEST_CASE_METHOD(PulsaLoad,
                 "LoadMovingBarrages_Should_RequireCurrentPlayerAsOwnerOnlyInWholeRegimentMode",
                 "[io][save][moving-barrages]")
{
    game->playMode = GENERATE(0, 1);
    saved.movingBarrage.owner = 1;
    CHECK(loadRecords({saved}) == (game->playMode == 1));
}

TEST_CASE_METHOD(PulsaLoad, "LoadMovingBarrages_Should_KeepLastPulsaStageAndDirection", "[io][save][moving-barrages]")
{
    saved.movingBarrage.state = 4;
    saved.motion->direction = 7;
    REQUIRE(loadRecords({saved}));
    const auto & barrage = game->session.battle->movingBarrages.front();
    CHECK(barrage.state == 4);
    CHECK(barrage.direction == 7);
    CHECK(barrage.stage == MovingBarrageStage::Settling);
}
