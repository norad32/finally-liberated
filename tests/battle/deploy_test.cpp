#include "fl/battle.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>

namespace
{

constexpr int flankAttack = 0x3200;
constexpr int relief = 0x4200;
constexpr int tiles = 70;
constexpr int homeDepth = 15;

struct Deployment
{
    UnitType infantry{.flags = unit_type_flag::infantry};
    DetachmentCard card{};
    std::unique_ptr<Session> session = std::make_unique<Session>();

    Deployment()
    {
        auto & map = session->map;
        map.width = tiles;
        map.height = tiles + (2 * map_limits::rowBias);
        map.cells.allocate(static_cast<size_t>(map.width) * static_cast<size_t>(map.height));
        REQUIRE(map.cells);
        session->count = 1;
        session->local.front() = &card;
        auto & unit = session->units.front();
        unit.unitType = &infantry;
        unit.position = {.x = 0, .y = -2};
    }

    [[nodiscard]] Cell & cell(int x, int y) const
    {
        return session->map.cells.at((x * session->map.height) + y + map_limits::rowBias);
    }

    // Leave the flanking zones as the only place to stand.
    void blockHomeEdge() const
    {
        for (int x = 0; x < homeDepth; x++)
        {
            for (int y = 0; y < tiles; y++)
            {
                cell(x, y).terrain = 4;
            }
        }
    }
};

} // namespace

TEST_CASE_METHOD(Deployment, "CanPlace_Should_AllowReliefCenter_If_ArmyDefends", "[battle][deployment]")
{
    session->zones = deploymentZones(relief, 1);
    CHECK(canPlace(session.get(), 35, 35));
}

TEST_CASE_METHOD(Deployment, "CanPlace_Should_RejectGapBetweenZones", "[battle][deployment]")
{
    session->zones = deploymentZones(relief, 1);
    CHECK_FALSE(canPlace(session.get(), 50, 35));
}

TEST_CASE_METHOD(Deployment, "PlaceSelected_Should_MoveUnitBetweenZones", "[battle][deployment]")
{
    session->zones = deploymentZones(relief, 1);
    session->units.front().position = {.x = 60, .y = 35};
    REQUIRE(placeSelected(session.get(), 35, 35, 0));
    CHECK(session->units.front().position.x == 35);
}

TEST_CASE_METHOD(Deployment, "DeployForce_Should_FaceUnitAlongItsZone_If_HomeEdgeIsBlocked", "[battle][deployment]")
{
    session->scenario = flankAttack;
    blockHomeEdge();
    REQUIRE(deployForce(session.get(), 0));
    const auto & position = session->units.front().position;
    REQUIRE(position.x >= 50);
    CHECK(board::heading(position.facing) == (position.y < 10 ? 4 : 0));
}

TEST_CASE_METHOD(Deployment, "DeployForce_Should_LeaveFlankUnshaded_If_PlayerLeadsFlankAttack", "[battle][deployment]")
{
    session->scenario = flankAttack;
    REQUIRE(deployForce(session.get(), 0));
    CHECK_FALSE(cell(60, 5).outside);
}

TEST_CASE_METHOD(Deployment, "DeployForce_Should_ShadeGapBetweenZones", "[battle][deployment]")
{
    session->scenario = flankAttack;
    REQUIRE(deployForce(session.get(), 0));
    CHECK(cell(60, 35).outside);
}
