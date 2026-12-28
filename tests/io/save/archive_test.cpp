#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/io/save/roster_file.hpp"
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{

namespace battle = save_io::battle_file;
namespace header = save_io::header_file;
namespace roster = save_io::roster_file;

template <typename Record>
size_t sizeOf()
{
    return save_io::encode(Record{}).size();
}

// Every byte is different from its neighbours, so a field in the wrong place shows.
std::vector<uint8_t> pattern(size_t size)
{
    std::vector<uint8_t> bytes(size);

    for (size_t i = 0; i < size; i++)
    {
        bytes.at(i) = static_cast<uint8_t>((i * 7) + 3);
    }

    return bytes;
}

Reader readerOf(const std::vector<uint8_t> & bytes)
{
    return {.p = bytes.data(), .left = bytes.size(), .failed = false};
}

} // namespace

TEMPLATE_TEST_CASE("Decode_Should_KeepEveryByte",
                   "[io][save][archive]",
                   header::SlotRecord,
                   header::CampaignRecord,
                   roster::RegimentRecord,
                   roster::CompanyRecord,
                   roster::DetachmentRecord,
                   battle::BattleRecord,
                   battle::ObjectiveRecord,
                   battle::PlayerRecord,
                   battle::CompanyRecord,
                   battle::DetachmentRecord,
                   battle::UnitRecord,
                   battle::SquadRecord,
                   battle::FlyerRecord,
                   battle::EquipmentRecord,
                   battle::TitanRecord,
                   battle::SelectionRecord,
                   battle::MovingBarrageRecord,
                   battle::MovingBarrageMotionRecord,
                   battle::LossRecord)
{
    const auto bytes = pattern(sizeOf<TestType>());
    auto reader = readerOf(bytes);
    const auto record = save_io::decode<TestType>(reader);
    CHECK(save_io::encode(record.value_or(TestType{})) == bytes);

    auto shorter = readerOf(bytes);
    shorter.left--;
    CHECK_FALSE(save_io::decode<TestType>(shorter));
}

TEST_CASE("Encode_Should_KeepOriginalRecordSizes", "[io][save][archive]")
{
    CHECK(sizeOf<header::SlotRecord>() == 48);
    CHECK(sizeOf<header::CampaignRecord>() == 2279);
    CHECK(sizeOf<roster::RegimentRecord>() == 4130);
    CHECK(sizeOf<roster::CompanyRecord>() == 66);
    CHECK(sizeOf<roster::DetachmentRecord>() == 35);
    CHECK(sizeOf<battle::DetachmentRecord>() == 42);
    CHECK(sizeOf<battle::UnitRecord>() == 56);
    CHECK(sizeOf<battle::LossRecord>() == 14);
}

TEST_CASE("Encode_Should_WriteLowestByteFirst", "[io][save][archive]")
{
    CHECK(save_io::encode(battle::FlyerRecord{.altitude = 0x12345678U}) == std::vector<uint8_t>{0x78, 0x56, 0x34, 0x12});
}
