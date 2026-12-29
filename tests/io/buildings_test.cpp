#include "fl/battle/board.hpp"
#include "fl/battle/map.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "support/battle_save.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using std::literals::string_view_literals::operator""sv;

// A synthetic MUK directory with one 60-byte BDG member at offset 77.
// Its footprint covers just the anchor tile and allows a crossing.
constexpr auto buildingArchive = "MUK file (C) Holistic Design 1997\x1a\0\0\0\0\0\0"
                                 "\x01\0\x64\0\0\0\0\0\0\0\0\0\0\0\0\0"
                                 "WATCHTWR.bdg\0\x4d\0\0\0\x3c\0\0\0"
                                 "(C) 1996 H.D.I. Version 3.00 Structures\x1a"
                                 "\x01\0\x01\0\0\0\x01\0\0\0\0\0"
                                 "\0\0\0\0\x02\0\x01\0"sv;

// Both buildings occupy (2, -1), but have different costs and damage.
constexpr auto first = "WATCHTWR\x02\0\xff\xff"
                       "\x03\0\0\0\x05\0\0\0\x09\0\0\0\x04"
                       "\x34\x12\0\0\x12\0\0\0\x07"sv;
constexpr auto second = "WATCHTWR\x02\0\xff\xff"
                        "\x06\0\0\0\x01\0\0\0\0\0\0\0\0"
                        "\x01\0\0\0\x03\0\0\0\x08"sv;
static_assert(buildingArchive.size() == 137 && first.size() == 34 && second.size() == 34);

struct BuildingSave : test_support::BattleSave
{
    Map & map = game->session.map;
    std::string records = std::string{"\x02\0", 2}.append(first).append(second);

    BuildingSave()
    {
        map.width = 8;
        map.height = 8;
        map.tiles.allocate(64);
        REQUIRE(map.tiles);
        map.buildingArchive = Asset{buildingArchive.size()};
        REQUIRE(map.buildingArchive.bytes != nullptr);
        std::ranges::copy(buildingArchive, std::span{map.buildingArchive.bytes, map.buildingArchive.size}.begin());
    }

    [[nodiscard]] bool restore() const
    {
        const std::vector<uint8_t> bytes(records.begin(), records.end());
        Reader reader{.p = bytes.data(), .left = bytes.size()};
        return restoreBuildings(&reader, map);
    }
};

} // namespace

TEST_CASE_METHOD(BuildingSave, "RestoreBuildings_Should_ApplyLastCost_If_FootprintsOverlap", "[io][buildings]")
{
    REQUIRE(restore());
    const Tile * tile = mapTile(map, 2, -1);
    REQUIRE(tile != nullptr);
    CHECK(board::terrainKind(tile->terrain) == board::buildingTerrain);
}

TEST_CASE_METHOD(BuildingSave, "RestoreBuildings_Should_FindDamageableBuildingUnderRuin", "[io][buildings]")
{
    REQUIRE(restore());
    const Building * building = findDamageable(map, 2, -1);
    REQUIRE(building != nullptr);
    CHECK(building->damage == 9);
}

TEST_CASE_METHOD(BuildingSave, "RestoreBuildings_Should_RejectTruncatedLastRecord", "[io][buildings]")
{
    records.pop_back();
    CHECK_FALSE(restore());
}

TEST_CASE_METHOD(BuildingSave, "RestoreBuildings_Should_RejectUnknownBuilding", "[io][buildings]")
{
    records.at(2) = 'X';
    CHECK_FALSE(restore());
}

TEST_CASE_METHOD(BuildingSave, "SaveSlot_Should_ReverseRestoredBuildingRecords", "[io][save][buildings]")
{
    REQUIRE(restore());
    REQUIRE(store());

    const auto expected = std::string{"\x02\0", 2}.append(second).append(first);
    CHECK(read("0.dat").contains(expected));
}
