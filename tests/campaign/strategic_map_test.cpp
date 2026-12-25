#include "fl/campaign/strategic_map.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

TEST_CASE("RegionHop_Should_ReturnFirstStepOfShortestRoute", "[campaign][strategic-map]")
{
    auto session = std::make_unique<Session>();
    session->regions.at(1).neighbors = {2, 3, -1};
    session->regions.at(2).neighbors = {4, -1};
    session->regions.at(4).neighbors = {5, -1};
    session->regions.at(3).neighbors = {5, -1};

    CHECK(regionHop(session.get(), 1, 5) == 3);
}

TEST_CASE("RegionHop_Should_ReportNoRoute_If_OnlyLinksFormACycle", "[campaign][strategic-map]")
{
    auto session = std::make_unique<Session>();
    session->regions.at(1).neighbors = {2, -1};
    session->regions.at(2).neighbors = {1, -1};

    CHECK(regionHop(session.get(), 1, 3) == -1);
}
