#include "fl/io/reader.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string_view>
#include <vector>

namespace
{

using std::literals::string_view_literals::operator""sv;

// A single MUK member at byte 77. All thirteen name bytes are occupied.
constexpr auto archive = "MUK file (C) Holistic Design 1997\x1a\0\0\0\0\0\0"
                         "\x01\0\x64\0\0\0\0\0\0\0\0\0\0\0\0\0"
                         "ABCDEFGHI.BIN\x4d\0\0\0\x01\0\0\0\x2a"sv;
static_assert(archive.size() == 78);

} // namespace

TEST_CASE("ArchiveMember_Should_MatchMixedCaseName_If_FieldHasNoTerminator", "[io][data]")
{
    std::vector<uint8_t> bytes(archive.begin(), archive.end());
    auto member = archiveMember({.bytes = bytes.data(), .size = bytes.size()}, "Abcdefghi.bin");
    CHECK(byte(&member) == 42);
}

TEST_CASE("ArchiveMember_Should_RejectShorterKeyWithMatchingPrefix", "[io][data]")
{
    std::vector<uint8_t> bytes(archive.begin(), archive.end());
    CHECK(archiveMember({.bytes = bytes.data(), .size = bytes.size()}, "ABCDEFGHI").failed);
}

TEST_CASE("Dword_Should_DecodeLittleEndianValues", "[io][data]")
{
    constexpr std::array<uint8_t, 4> bytes{0x78, 0x56, 0x34, 0x12};
    Reader reader{.p = bytes.data(), .left = bytes.size()};

    CHECK(dword(&reader) == 0x12345678U);
}

TEST_CASE("Dword_Should_PreserveLowWord_If_HighWordIsTruncated", "[io][data]")
{
    constexpr std::array<uint8_t, 3> bytes{0x34, 0x12, 0xff};
    Reader reader{.p = bytes.data(), .left = bytes.size()};

    CHECK(dword(&reader) == 0x1234U);
}

TEST_CASE("Read_Should_RejectFurtherReads_If_PreviousReadWasShort", "[io][data]")
{
    constexpr std::array<uint8_t, 1> bytes{42};
    Reader reader{.p = bytes.data(), .left = bytes.size()};
    REQUIRE_FALSE(reader.read(2).has_value());

    CHECK_FALSE(reader.read(1).has_value());
}

TEST_CASE("Message_Should_ReturnTerminatedText_If_BufferFitsExactly", "[io][data]")
{
    constexpr std::array<uint8_t, 13> table{2, 0, 1, 0, 1, 0, 'A', 2, 0, 2, 0, 'O', 'K'};
    std::array<char, 3> output{'?', '?', '?'};
    REQUIRE(message({.p = table.data(), .left = table.size()}, 2, output.data(), output.size()));

    CHECK(output == std::to_array("OK"));
}

TEST_CASE("Message_Should_RejectText_If_NoRoomForTerminator", "[io][data]")
{
    constexpr std::array<uint8_t, 8> table{1, 0, 2, 0, 2, 0, 'O', 'K'};
    std::array<char, 2> output{};

    CHECK_FALSE(message({.p = table.data(), .left = table.size()}, 2, output.data(), output.size()));
}
