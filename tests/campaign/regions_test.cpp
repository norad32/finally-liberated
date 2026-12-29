#include "fl/campaign/strategic_map.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

TEST_CASE("RegionHop_Should_ReturnFirstStepOfShortestRoute", "[campaign][regions]")
{
    auto session = std::make_unique<Session>();
    session->regions.at(1).neighbours = {2, 3, -1};
    session->regions.at(2).neighbours = {4, -1};
    session->regions.at(4).neighbours = {5, -1};
    session->regions.at(3).neighbours = {5, -1};

    CHECK(regionHop(session.get(), 1, 5) == 3);
}

TEST_CASE("RegionHop_Should_ReportNoRoute_If_OnlyLinksFormACycle", "[campaign][regions]")
{
    auto session = std::make_unique<Session>();
    session->regions.at(1).neighbours = {2, -1};
    session->regions.at(2).neighbours = {1, -1};

    CHECK(regionHop(session.get(), 1, 3) == -1);
}

TEST_CASE("RegionHop_Should_PreferLowerRegionNumber_If_RoutesAreEquallyShort", "[campaign][regions]")
{
    auto session = std::make_unique<Session>();
    session->regions.at(1).neighbours = {4, 2, -1};
    session->regions.at(4).neighbours = {5, -1};
    session->regions.at(2).neighbours = {5, -1};

    CHECK(regionHop(session.get(), 1, 5) == 2);
}

TEST_CASE("RegionHop_Should_IgnoreEighthLink", "[campaign][regions]")
{
    auto session = std::make_unique<Session>();
    session->regions.at(1).neighbours = {1, 1, 1, 1, 1, 1, 1, 2};

    CHECK(regionHop(session.get(), 1, 2) == -1);
}
