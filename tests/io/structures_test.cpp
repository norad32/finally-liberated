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
// Its footprint covers just the anchor cell and allows a crossing.
constexpr auto buildings = "MUK file (C) Holistic Design 1997\x1a\0\0\0\0\0\0"
                           "\x01\0\x64\0\0\0\0\0\0\0\0\0\0\0\0\0"
                           "WATCHTWR.bdg\0\x4d\0\0\0\x3c\0\0\0"
                           "(C) 1996 H.D.I. Version 3.00 Structures\x1a"
                           "\x01\0\x01\0\0\0\x01\0\0\0\0\0"
                           "\0\0\0\0\x02\0\x01\0"sv;

// Both structures occupy (2, -1), but have different costs and damage.
constexpr auto first = "WATCHTWR\x02\0\xff\xff"
                       "\x03\0\0\0\x05\0\0\0\x09\0\0\0\x04"
                       "\x34\x12\0\0\x12\0\0\0\x07"sv;
constexpr auto second = "WATCHTWR\x02\0\xff\xff"
                        "\x06\0\0\0\x01\0\0\0\0\0\0\0\0"
                        "\x01\0\0\0\x03\0\0\0\x08"sv;
static_assert(buildings.size() == 137 && first.size() == 34 && second.size() == 34);

struct StructureSave : test_support::BattleSave
{
    Map & map = game->session.map;
    std::string records = std::string{"\x02\0", 2}.append(first).append(second);

    StructureSave()
    {
        map.width = 8;
        map.height = 8;
        map.cells.allocate(64);
        REQUIRE(map.cells);
        map.buildings = Asset{buildings.size()};
        REQUIRE(map.buildings.bytes != nullptr);
        std::ranges::copy(buildings, std::span{map.buildings.bytes, map.buildings.size}.begin());
    }

    [[nodiscard]] bool restore() const
    {
        const std::vector<uint8_t> bytes(records.begin(), records.end());
        Reader reader{.p = bytes.data(), .left = bytes.size()};
        return restoreStructures(&reader, map);
    }
};

} // namespace

TEST_CASE_METHOD(StructureSave, "RestoreStructures_Should_ApplyLastCost_If_FootprintsOverlap", "[io][structures]")
{
    REQUIRE(restore());
    const Cell * cell = mapCell(map, 2, -1);
    REQUIRE(cell != nullptr);
    CHECK(board::terrainKind(cell->terrain) == 6);
}

TEST_CASE_METHOD(StructureSave, "RestoreStructures_Should_FindDamageableBuildingUnderRuin", "[io][structures]")
{
    REQUIRE(restore());
    const Structure * building = findDamageable(map, 2, -1);
    REQUIRE(building != nullptr);
    CHECK(building->damage == 9);
}

TEST_CASE_METHOD(StructureSave, "RestoreStructures_Should_RejectTruncatedLastRecord", "[io][structures]")
{
    records.pop_back();
    CHECK_FALSE(restore());
}

TEST_CASE_METHOD(StructureSave, "RestoreStructures_Should_RejectUnknownBuilding", "[io][structures]")
{
    records.at(2) = 'X';
    CHECK_FALSE(restore());
}

TEST_CASE_METHOD(StructureSave, "SaveSlot_Should_ReverseRestoredStructureRecords", "[io][save][structures]")
{
    REQUIRE(restore());
    REQUIRE(saveSlot(game.get(), 0, "Battle"));

    const auto expected = std::string{"\x02\0", 2}.append(second).append(first);
    CHECK(read("0.dat").contains(expected));
}
