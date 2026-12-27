#include "fl/session.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <iterator>
#include <memory>

namespace
{

struct UsedSession
{
    std::unique_ptr<Session> session = std::make_unique<Session>();

    UsedSession()
    {
        std::ranges::fill(session->regiment, 'x');
        session->region_count = 1;
        session->regions.front().income = 1;
        session->regions.back().income = 1;
        session->round = 1;
        session->force_index = 1;
        session->left = 1;
    }

    [[nodiscard]] bool startsOver() const
    {
        return (session->round == 0) && (session->force_index == 0) && (session->left == 0);
    }
};

} // namespace

TEST_CASE_METHOD(UsedSession, "SessionReset_Should_KeepRegionsAndRegiment_If_Retained", "[session]")
{
    session->reset(true);
    CHECK(startsOver());
    CHECK(std::ranges::count(session->regiment, 'x') == std::ssize(session->regiment));
    CHECK(session->region_count == 1);
    CHECK(session->regions.front().income == 1);
    CHECK(session->regions.back().income == 1);
}

TEST_CASE_METHOD(UsedSession, "SessionReset_Should_ClearRegionsAndRegiment_If_NotRetained", "[session]")
{
    session->reset(false);
    CHECK(startsOver());
    CHECK(session->regiment.front() == '\0');
    CHECK(session->region_count == 0);
    CHECK(session->regions.back().income == 0);
}
