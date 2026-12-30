#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::BattleSave;
using test_support::EditedBattle;

struct SparseRosterSave : BattleSave
{
    SparseRosterSave()
    {
        game->session.armies.front().roster.mask = 9; // First and fourth companies.
        game->session.armies.front().companies = 2;
    }

    [[nodiscard]] std::string lastCompanyIndex() const
    {
        REQUIRE(store());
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
        REQUIRE(store());
        const auto data = read("0.dat");
        // Two 34-byte headers and two 42-byte detachments without units.
        constexpr size_t companyBytes = 152;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= companyBytes + tailBytes);
        return data.substr(data.size() - companyBytes - tailBytes, companyBytes);
    }
};

} // namespace

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectCompanyInWrongSlot", "[io][save][company]")
{
    checkDamage([](auto & battle) { battle.players.front().companies.front().company.index = 1; },
                "company 1: company number 1 instead of 0");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_AcceptCompactIndexForSparseRoster", "[io][save][company]")
{
    auto & army = game->session.armies.front();
    army.roster.mask = 8;
    army.roster.currentCompany = 3;
    army.company.front() = 3;
    REQUIRE(load([](auto & battle) { battle.players.front().companies.front().company.index = 0; }));
    CHECK(game->session.armies.front().roster.mask == 8);
    CHECK(game->session.armies.front().company.front() == 0);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectInvalidCompanyFacing", "[io][save][company]")
{
    checkDamage([](auto & battle) { battle.players.front().companies.front().company.facing = 8; }, "company 1: facing 8");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectFifthDetachmentInCompany", "[io][save][company]")
{
    checkDamage(
        [](auto & battle)
        {
            auto & company = battle.players.front().companies.front();
            company.company.detachments = 5;
            company.detachments.resize(5);
        },
        "company 1: detachments 5");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectNonzeroReservedCompanyFields", "[io][save][company]")
{
    const int field = GENERATE(1, 2, 3);
    CAPTURE(field);
    checkDamage(
        [field](auto & battle)
        {
            auto & company = battle.players.front().companies.front().company;
            company.unused.back() = field == 1;
            company.unused2.back() = field == 2;
            company.unused3 = field == 3;
        },
        "company 1: unused values");
}

TEST_CASE_METHOD(CompanySave, "SaveSlot_Should_UseLastDetachmentFacing_If_CompanyHasMixedFacings", "[io][save][company]")
{
    CHECK(savedCompanies().substr(16, 4) == "\x05\0\0\0"sv);
}

TEST_CASE_METHOD(CompanySave, "SaveSlot_Should_CountOnlyDetachmentsAssignedToCompany", "[io][save][company]")
{
    game->session.armies.at(1).company.at(1) = 1;
    CHECK(savedCompanies().starts_with("\x01\0\0\0"sv));
}

TEST_CASE_METHOD(CompanySave, "SaveSlot_Should_KeepEmptyCompanyWithZeroFacing", "[io][save][company]")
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
