#include "fl/game.hpp"
#include "fl/session.hpp"
#include "support/tactical_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <string_view>

namespace
{

using test_support::TacticalSave;
using std::literals::string_view_literals::operator""sv;

struct HotseatSave : TacticalSave
{
    HotseatSave()
    {
        session.armies.at(1).human = true;
        session.armies.at(1).roster.mask = 8;
    }

    [[nodiscard]] std::string savedCompany() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // The last company has one detachment with two unextended units.
        constexpr size_t headerBytes = 34;
        constexpr size_t followingBytes = 42 + (2 * 56) + 24;
        REQUIRE(data.size() >= headerBytes + followingBytes);
        return data.substr(data.size() - followingBytes - headerBytes, headerBytes);
    }
};

} // namespace

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_WriteTwoAsPlayerCount", "[io][save][tactical]")
{
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat").substr(6527, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepComputerCompaniesContiguous_If_RosterMaskHasGaps", "[io][save][tactical]")
{
    session.armies.at(1).roster.mask = 8;
    CHECK(players().substr(128, 8) == "\x01\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(HotseatSave, "SaveSlot_Should_UseOriginalCompanySlotForSecondHotseatPlayer", "[io][save][tactical]")
{
    session.armies.at(1).company.front() = 3;
    const std::string fourthCompany = std::string{"\x01\0\0\0\x03", 5} + std::string(29, '\0');
    CHECK(savedCompany() == fourthCompany);
}

TEST_CASE_METHOD(HotseatSave, "SaveSlot_Should_CompactSecondHotseatCompany_If_BattleWasRestored", "[io][save][tactical]")
{
    session.restored = true;
    CHECK(savedCompany() == '\x01' + std::string(33, '\0'));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_WriteCompaniesInSlotOrder_If_CardsAreReversed", "[io][save][tactical]")
{
    splitDetachments();
    session.armies.at(1).companies = 2;
    session.armies.at(1).company.front() = 1;
    CHECK(players().at(128 + 34 + 42 + 50) == 7);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepEmptyCompanyBetweenOccupiedCompanies", "[io][save][tactical]")
{
    splitDetachments();
    session.armies.at(1).companies = 3;
    session.armies.at(1).company.at(1) = 2;
    CHECK(players().substr(128 + 34 + 42 + 56, 8) == "\0\0\0\0\x01\0\0\0"sv);
}
