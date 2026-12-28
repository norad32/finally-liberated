#include "ui/quick.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <new>

namespace
{

struct Companies
{
    Leader leader{};
    std::unique_ptr<QuickGame> quick{new (std::nothrow) QuickGame{}};
};

} // namespace

TEST_CASE_METHOD(Companies, "ChosenCompany_Should_StayOnScreen", "[ui][quick]")
{
    quick->companies.front().leader = quick->companies.at(2).leader = &leader;
    quick->slot = 2;
    CHECK(chosenCompany(*quick) == 2);
}

TEST_CASE_METHOD(Companies, "ChosenCompany_Should_BeTheFirst_If_LeaderListWasCancelled", "[ui][quick]")
{
    quick->companies.at(1).leader = &leader;
    quick->slot = 3;
    CHECK(chosenCompany(*quick) == 1);
}
