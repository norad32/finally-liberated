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
using test_support::BattleSave;

struct SparseRosterSave : BattleSave
{
    SparseRosterSave()
    {
        game->session.armies.front().roster.mask = 9; // First and fourth companies.
        game->session.armies.front().companies = 2;
    }

    [[nodiscard]] std::string lastCompanyIndex() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // The last empty company precedes the opposing player and battle tail.
        constexpr size_t fromEnd = 34 + 64 + 24;
        REQUIRE(data.size() >= fromEnd);
        return data.substr(data.size() - fromEnd + 4, 4);
    }
};

struct CompanySave : BattleSave
{
    const DetachmentCard card{.key = 101};

    CompanySave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 2;
        // Two depleted detachments with different facings in the first
        // company. The second company has no detachments.
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).cards.at(1) = &card;
        session.armies.at(1).detachmentFlags.front() = 0x40U;
        session.armies.at(1).detachmentFlags.at(1) = 0x40U;
        session.armies.at(1).anchors.front().facing = 6;
        session.armies.at(1).anchors.at(1).facing = 5;
    }

    [[nodiscard]] std::string savedCompanies() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // Two 34-byte headers and two 42-byte detachments without units.
        constexpr size_t companyBytes = 152;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= companyBytes + tailBytes);
        return data.substr(data.size() - companyBytes - tailBytes, companyBytes);
    }
};

} // namespace

TEST_CASE_METHOD(CompanySave, "SaveSlot_Should_UseLastDetachmentFacing_If_CompanyHasMixedFacings", "[io][save][company]")
{
    CHECK(savedCompanies().substr(16, 4) == "\x05\0\0\0"sv);
}

TEST_CASE_METHOD(CompanySave, "SaveSlot_Should_CountOnlyDetachmentsAssignedToCompany", "[io][save][company]")
{
    game->session.armies.at(1).company.at(1) = 1;
    CHECK(savedCompanies().starts_with("\x01\0\0\0"sv));
}

TEST_CASE_METHOD(CompanySave, "SaveSlot_Should_KeepEmptyCompanyWithZeroHeading", "[io][save][company]")
{
    const std::string emptyCompany = std::string{"\0\0\0\0\x01\0\0\0", 8} + std::string(26, '\0');
    CHECK(savedCompanies().ends_with(emptyCompany));
}

TEST_CASE_METHOD(SparseRosterSave, "SaveSlot_Should_KeepOriginalCompanyIndex_If_RosterHasGaps", "[io][save][company]")
{
    CHECK(lastCompanyIndex() == "\x03\0\0\0"sv);
}

TEST_CASE_METHOD(SparseRosterSave, "SaveSlot_Should_CompactCompanyIndices_If_ResavingRestoredBattle", "[io][save][company]")
{
    game->session.restored = true;
    CHECK(lastCompanyIndex() == "\x01\0\0\0"sv);
}
