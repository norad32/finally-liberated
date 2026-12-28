#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/session.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct ReserveSave : test_support::BattleSave
{
    Session & session = game->session;

    ReserveSave()
    {
        session.flags = session_flag::opening;
        session.difficulty = 75;
        session.armies.front().roster.region = 17;
        session.campaignRegiments.front().labels.front().front() = {'R', 'e', 'd'};
        session.campaignRegiments.front().labels.front().back() = {'I', 'V'};
    }

    [[nodiscard]] std::string savedReserves() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // In this opening battle the lists follow an empty regiment. The regiment
        // index and a tactical battle with two empty players come next.
        constexpr size_t reserveOffset = 10741;
        constexpr size_t tailBytes = 4 + 206;
        REQUIRE(data.size() >= reserveOffset + tailBytes);
        return data.substr(reserveOffset, data.size() - reserveOffset - tailBytes);
    }
};

} // namespace

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_WriteBothCounts_If_ReservesAreEmpty", "[io][save][reserves]")
{
    CHECK(savedReserves() == std::string(8, '\0'));
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_CountOnlyCompaniesInFirstReserveList", "[io][save][reserves]")
{
    REQUIRE(reserve::storeCompany(session, 0));
    session.reserve_detachments.count = 2;
    CHECK(savedReserves().starts_with("\x01\0\0\0"sv));
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_PreserveCompanyTransferOrder", "[io][save][reserves]")
{
    session.campaignRegiments.front().labels.at(2).front() = {'B'};
    REQUIRE(reserve::storeCompany(session, 2));
    REQUIRE(reserve::storeCompany(session, 0));
    const auto records = savedReserves();
    CHECK(records.substr(4, 3) + records.substr(73, 7) == "\001B\0\003Red\002IV"sv);
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_KeepOriginalHome_If_RegimentMovesAfterTransfer", "[io][save][reserves]")
{
    REQUIRE(reserve::storeCompany(session, 0));
    session.armies.front().roster.region = 22;
    CHECK(savedReserves().at(76) == 17);
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_RetainImportedCompanyPadding", "[io][save][reserves]")
{
    auto & original = session.campaignRegiments.front().originals.front();
    original.header = 2;
    original.bytes.resize(68);
    original.bytes.at(12) = 0xab;
    REQUIRE(reserve::storeCompany(session, 0));
    CHECK(savedReserves().substr(16, 1) == "\xab"sv);
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_DistinguishChildTailFromCompanyHome", "[io][save][reserves]")
{
    const DetachmentCard card{.key = 123, .count = 1};
    session.armies.front().cards.front() = &card;
    session.armies.front().slots.front() = 1;
    auto & roster = session.armies.front().roster;
    roster.strength.front() = 1;
    roster.serial.front() = 1;
    roster.live.front() = 0x800000U;
    roster.tail.front() = 0xf1;
    REQUIRE(reserve::storeCompany(session, 0));
    session.armies.front().cards.front() = nullptr;
    CHECK(savedReserves().substr(111, 1) == "\xf1"sv);
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_KeepLooseDetachmentsInTransferOrder", "[io][save][reserves]")
{
    auto & loose = session.reserve_detachments;
    loose.count = 2;
    loose.records.front().fill(0x5a);
    loose.records.at(1).fill(0x31);
    CHECK(savedReserves().substr(8) == std::string(35, 'Z') + std::string(35, '1'));
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_CountLooseDetachmentsSeparatelyFromCompanies", "[io][save][reserves]")
{
    REQUIRE(reserve::storeCompany(session, 0));
    session.reserve_detachments.count = 2;
    CHECK(savedReserves().substr(77, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(ReserveSave, "StoreCompany_Should_RejectTransfer_If_CompanyListIsFull", "[io][save][reserves]")
{
    session.reserves.records.resize(1000);
    CHECK_FALSE(reserve::storeCompany(session, 0));
}

TEST_CASE_METHOD(ReserveSave, "SaveSlot_Should_KeepEveryReserve_If_ThereAreManyDetachments", "[io][save][reserves]")
{
    auto & loose = session.reserve_detachments;
    loose.count = 1000;
    loose.records.back().fill(0x31);
    CHECK(savedReserves().substr(8 + (999 * 35), 35) == std::string(35, '1'));
}
