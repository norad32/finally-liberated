#include "fl/battle/board.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include "support/allocation_failure.hpp"
#include "support/building_archive.hpp"
#include "support/private_directory.hpp"
#include "support/sprite_files.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace
{

using test_support::littleDword;
using test_support::littleWord;

std::string tower(uint16_t column, uint16_t row)
{
    return "WATCHTWR" + littleWord(column) + littleWord(row) + littleDword(board::buildingTerrain) +
           littleDword(board::difficultTerrain) + littleDword(9) + std::string(10, 0);
}

std::string flatMap(uint16_t width, uint16_t height)
{
    std::string bytes = "Copyright H.D.I., Version ";
    bytes.resize(40);
    const uint32_t tiles = uint32_t{width} * height;
    bytes += littleWord(50) + littleDword(176 + tiles) + littleWord(width) + littleWord(height);
    bytes += "plain" + std::string(4, 0);
    for (int i = 1; i < 14; i++)
    {
        bytes += "!empty!" + std::string(2, 0);
    }
    bytes.append((tiles * 2) + 4, 0);
    return bytes;
}

std::string tileSet(uint32_t count, uint32_t kind = 0)
{
    return "Tileset (C) 1996 HDI Ver 3.00\x1a" + littleDword(count) + littleDword(kind) + std::string(size_t{2051} * count, 0);
}

struct MapFile : test_support::PrivateDirectory
{
    Map map{};
    std::string bytes = flatMap(6, 12);

    MapFile()
    {
        REQUIRE(std::filesystem::create_directory(root / "mpp"));
        REQUIRE(std::filesystem::create_directory(root / "til"));
        write("til/plain.til", tileSet(1));
    }

    bool load()
    {
        write("mpp/flat.mpp", bytes);
        return loadMap(root.c_str(), "flat.mpp", map);
    }

    void placeTower() { bytes.replace(bytes.size() - 4, 2, littleWord(1) + tower(2, 2)); }

    void decorate(uint8_t column, uint32_t terrain)
    {
        bytes.replace(bytes.size() - 2, 2, littleWord(1));
        bytes += static_cast<char>(column);
        bytes += '\x02';
        bytes.append(18, 0);
        bytes += littleDword(terrain);
        bytes.append(11, 0);
    }
};

} // namespace

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAMissingMap", "[battle][map]")
{
    CHECK_FALSE(loadMap(root.c_str(), "missing.mpp", map));
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectANameThatWouldBeTruncated", "[battle][map]")
{
    const std::string longestName(59, 'a');
    write("mpp/" + longestName, bytes);
    REQUIRE(loadMap(root.c_str(), longestName.c_str(), map));
    CHECK_FALSE(loadMap(root.c_str(), (longestName + "b").c_str(), map));
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_AcceptTheSmallestAndLargestMapDimensions", "[battle][map]")
{
    const auto width = GENERATE(as<uint16_t>{}, 2, 3, 127, 128);
    const auto height = GENERATE(as<uint16_t>{}, 9, 10, 127, 128);
    CAPTURE(width, height);
    bytes = flatMap(width, height);
    REQUIRE(load());
    CHECK(map.width == int{width});
    CHECK(map.height == int{height});
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectInvalidDimensions", "[battle][map]")
{
    struct Size
    {
        uint16_t width;
        uint16_t height;
    };
    const auto size = GENERATE(Size{1, 12}, Size{129, 12}, Size{6, 8}, Size{6, 129});
    CAPTURE(size.width, size.height);
    bytes = flatMap(size.width, size.height);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectTruncatedRecords", "[battle][map]")
{
    const auto length = GENERATE(as<size_t>{}, 39, 41, 49, 58, 175, 319, 321, 323);
    CAPTURE(length);
    bytes.resize(length);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_KeepTheCurrentMap_If_AnotherMapCannotLoad", "[battle][map]")
{
    REQUIRE(load());
    bytes = flatMap(7, 14);
    bytes.pop_back();
    REQUIRE_FALSE(load());
    CHECK(map.width == 6);
    CHECK(map.height == 12);
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_KeepTheCurrentMap_If_TheNewMapRunsOutOfMemory", "[battle][map]")
{
    constexpr size_t count = 13;
    const size_t allocation = GENERATE(count * board::tileArea * sizeof(uint16_t),
                                       count * sizeof(uint16_t),
                                       count * sizeof(uint8_t),
                                       size_t{8} * 12 * sizeof(Tile),
                                       sizeof(Area));
    CAPTURE(allocation);
    REQUIRE(load());
    const auto * original = map.tiles.data();
    bytes = flatMap(8, 12);
    decorate(2, board::roadTerrain);
    write("mpp/flat.mpp", bytes);
    write("til/plain.til", tileSet(count));
    const test_support::AllocationFailure failure{allocation};
    const bool loaded = loadMap(root.c_str(), "flat.mpp", map);
    REQUIRE(failure.triggered());
    CHECK_FALSE(loaded);
    CHECK(map.tiles.data() == original);
    CHECK(map.width == 6);
    CHECK(map.areas == 0);
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAnUnknownSignature", "[battle][map]")
{
    bytes.front() = '?';
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectOtherMapVersions", "[battle][map]")
{
    const auto version = GENERATE(as<uint16_t>{}, 49, 51);
    CAPTURE(version);
    bytes.replace(40, 2, littleWord(version));
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAnInconsistentMapSize", "[battle][map]")
{
    const auto size = GENERATE(247U, 249U);
    CAPTURE(size);
    bytes.replace(42, 4, littleDword(size));
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAnUnterminatedTileSetName", "[battle][map]")
{
    bytes.replace(50, 9, "123456789");
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAMissingTileSet", "[battle][map]")
{
    bytes.replace(50, 5, "other");
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAnInvalidTileSetSignature", "[battle][map]")
{
    auto tiles = tileSet(1);
    tiles.front() = '?';
    write("til/plain.til", tiles);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAnIncompleteTileSetHeader", "[battle][map]")
{
    write("til/plain.til", "Tileset");
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectATruncatedTileSet", "[battle][map]")
{
    auto tiles = tileSet(1);
    tiles.pop_back();
    write("til/plain.til", tiles);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAnInvalidTileCount", "[battle][map]")
{
    const auto count = GENERATE(0U, 129U);
    CAPTURE(count);
    write("til/plain.til", tileSet(count));
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_AcceptTheLastTileInAFullSet", "[battle][map]")
{
    write("til/plain.til", tileSet(128));
    bytes.replace(176, 2, littleWord(0x3f80));
    CHECK(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectUnavailableTiles", "[battle][map]")
{
    const auto tile = GENERATE(as<uint16_t>{}, 0x000d, 0x000e, 0x0080);
    CAPTURE(tile);
    bytes.replace(176, 2, littleWord(tile));
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectABaseOnlyTileSetInTheSecondSlot", "[battle][map]")
{
    write("til/plain.til", tileSet(1, 2));
    REQUIRE(load());
    bytes.replace(59, 9, "plain" + std::string(4, 0));
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_AllowAnOrdinaryTileSetInTheLastSlot", "[battle][map]")
{
    bytes.replace(167, 9, "plain" + std::string(4, 0));
    bytes.replace(176, 2, littleWord(13));
    CHECK(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_ApplyDecorationTerrain", "[battle][map]")
{
    const auto terrain = GENERATE(board::roadTerrain, board::barrageTerrain);
    CAPTURE(terrain);
    decorate(2, terrain);
    REQUIRE(load());
    const Tile * tile = mapTile(map, 2, 2);
    REQUIRE(tile);
    CHECK(board::terrainKind(tile->terrain) == terrain);
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_PreserveTerrain_If_DecorationHasNoMovementCost", "[battle][map]")
{
    decorate(2, UINT32_MAX);
    REQUIRE(load());
    const Tile * tile = mapTile(map, 2, 2);
    REQUIRE(tile);
    CHECK(board::terrainKind(tile->terrain) == board::openTerrain);
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectDecorationOutsideTheLastColumn", "[battle][map]")
{
    decorate(6, board::roadTerrain);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectUnknownDecorationTerrain", "[battle][map]")
{
    decorate(2, 8);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectATruncatedDecoration", "[battle][map]")
{
    decorate(2, board::roadTerrain);
    bytes.pop_back();
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RequireTheBuildingArchive_If_TheMapHasBuildings", "[battle][map]")
{
    placeTower();
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectInvalidBuildingRecords", "[battle][map]")
{
    const auto offset = GENERATE(as<size_t>{}, 56, 77, 123);
    CAPTURE(offset);
    placeTower();
    std::string archive{test_support::buildingArchive};
    archive.at(offset) = '?';
    write("bdg.muk", archive);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_UseTheBuildingCost_If_AFootprintAllowsCrossing", "[battle][map]")
{
    placeTower();
    write("bdg.muk", test_support::buildingArchive);
    REQUIRE(load());
    const Tile * tile = mapTile(map, 2, 2);
    REQUIRE(tile);
    CHECK(board::terrainKind(tile->terrain) == board::buildingTerrain);
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_MakeABuildingImpassable_If_ItHasNoCrossings", "[battle][map]")
{
    placeTower();
    std::string archive{test_support::buildingArchive};
    archive.replace(135, 2, littleWord(0));
    write("bdg.muk", archive);
    REQUIRE(load());
    const Tile * tile = mapTile(map, 2, 2);
    REQUIRE(tile);
    CHECK(board::terrainKind(tile->terrain) == board::impassableTerrain);
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RejectAnIncompleteBuildingHeader", "[battle][map]")
{
    placeTower();
    std::string archive{test_support::buildingArchive};
    archive.replace(121, 2, littleWord(1));
    write("bdg.muk", archive);
    CHECK_FALSE(load());
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_RequireTheExactNumberOfFootprintTiles", "[battle][map]")
{
    const auto count = GENERATE(as<uint16_t>{}, 0, 1, 2);
    CAPTURE(count);
    placeTower();
    std::string archive{test_support::buildingArchive};
    archive.replace(123, 2, littleWord(count));
    write("bdg.muk", archive);
    CHECK(load() == (count == 1));
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_ShareTheEdgeColumnForTwoTilesOnEitherSide", "[battle][map]")
{
    const int column = GENERATE(-3, -2, -1, 0, 5, 6, 7, 8);
    CAPTURE(column);
    placeTower();
    std::string archive{test_support::buildingArchive};
    archive.replace(129, 2, littleWord(static_cast<uint16_t>(column - 2)));
    write("bdg.muk", archive);
    REQUIRE(load());
    const int row = (column % 2 == 0) ? 2 : 3;
    const bool edge = (column == -2) || (column == -1) || (column == 6) || (column == 7);
    CHECK(map.edge.at(row).crossings == (edge ? 0x8001 : 0));
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_ClipTheSharedEdgeColumnAtItsRowLimits", "[battle][map]")
{
    const int row = GENERATE(-1, 0, 1, 12, 13, 14);
    CAPTURE(row);
    placeTower();
    std::string archive{test_support::buildingArchive};
    archive.replace(129, 4, littleWord(4) + littleWord(static_cast<uint16_t>(row - 2)));
    write("bdg.muk", archive);
    REQUIRE(load());
    const bool clipped = (row == -1) || (row == 14);
    CHECK(std::ranges::count(map.edge, 0x8001, &Tile::crossings) == (clipped ? 0 : 1));
}

TEST_CASE_METHOD(MapFile, "LoadMap_Should_ApplyDecorationsAfterBuildings", "[battle][map]")
{
    placeTower();
    write("bdg.muk", test_support::buildingArchive);
    decorate(2, board::roadTerrain);
    REQUIRE(load());
    const Tile * tile = mapTile(map, 2, 2);
    REQUIRE(tile);
    CHECK(board::terrainKind(tile->terrain) == board::roadTerrain);
}

TEST_CASE_METHOD(MapFile, "RestoreBuildings_Should_ReplaceThePreviousFootprint", "[battle][map]")
{
    placeTower();
    write("bdg.muk", test_support::buildingArchive);
    REQUIRE(load());
    REQUIRE(findDamageable(map, 2, 2));
    const auto record = littleWord(1) + tower(3, 1);
    const std::vector<uint8_t> data(record.begin(), record.end());
    Reader reader{.p = data.data(), .left = data.size()};
    REQUIRE(restoreBuildings(&reader, map));
    CHECK(findDamageable(map, 2, 2) == nullptr);
    CHECK(findDamageable(map, 3, 1) != nullptr);
}

TEST_CASE_METHOD(MapFile, "RestoreBuildings_Should_RejectAnInvalidTowerPosition", "[battle][map]")
{
    placeTower();
    write("bdg.muk", test_support::buildingArchive);
    REQUIRE(load());
    const auto record = littleWord(1) + tower(6, 2);
    const std::vector<uint8_t> data(record.begin(), record.end());
    Reader reader{.p = data.data(), .left = data.size()};
    CHECK_FALSE(restoreBuildings(&reader, map));
}
