#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/limits.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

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
        session->armies.front().cards.front() = &card;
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

TEST_CASE_METHOD(Deployment, "DeployForce_Should_KeepSecondAllyInItsStrip", "[battle][deployment]")
{
    session->scenario = 0x1200;
    session->army_count = 3;
    session->armies.front().faction = session->armies.at(2).faction = faction_id::imperial;
    session->armies.at(1).faction = faction_id::ork;
    session->armies.at(2).cards.front() = &card;
    session->units.front().side = 2;

    // Cover makes every tile worth defending.
    for (Cell & tile : session->map.cells.view())
    {
        tile.terrain = 1;
    }

    REQUIRE(deployForce(session.get(), 2));
    CHECK(session->units.front().position.y >= 35);
}

namespace
{

struct Muster : Deployment
{
    static constexpr int home = 5;
    static constexpr int flank = 60;
    UnitType heavy{.flags = unit_type_flag::infantry};

    // One light unit on the flank and one heavy unit on the home edge.
    void split(int flankPoints, int homePoints)
    {
        session->zones = deploymentZones(flankAttack, 0);
        session->count = 2;
        infantry.price = static_cast<int16_t>(flankPoints);
        heavy.price = static_cast<int16_t>(homePoints);
        session->units.front().position = {.x = flank, .y = 5};
        session->units.at(1).unitType = &heavy;
        session->units.at(1).position = {.x = home, .y = 5};
    }

    void enlist(int count, int price)
    {
        infantry.price = static_cast<int16_t>(price);
        card.price = static_cast<int16_t>(count * price);
        session->count = count;

        for (Unit & unit : std::span{session->units}.first(static_cast<size_t>(count)))
        {
            unit = session->units.front();
        }
    }
};

} // namespace

TEST_CASE_METHOD(Muster, "WithinZoneLimits_Should_AcceptFlank_If_ShareEqualsLimit", "[battle][deployment]")
{
    split(25, 75);
    CHECK(withinZoneLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinZoneLimits_Should_RejectFlank_If_ShareExceedsLimit", "[battle][deployment]")
{
    split(26, 74);
    CHECK_FALSE(withinZoneLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinZoneLimits_Should_RoundShareDown", "[battle][deployment]")
{
    split(259, 741);
    CHECK(withinZoneLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinZoneLimits_Should_IgnoreOpponent", "[battle][deployment]")
{
    split(26, 74);
    session->units.front().side = 1;
    CHECK(withinZoneLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinZoneLimits_Should_IgnoreStrikeCraftPosition", "[battle][deployment]")
{
    split(26, 74);
    infantry.flags = unit_type_flag::strikeCraft;
    CHECK(withinZoneLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinZoneLimits_Should_RejectRelief_If_CenterIsEmpty", "[battle][deployment]")
{
    session->zones = deploymentZones(relief, 1);
    infantry.price = 10;
    session->units.front().side = 1;
    session->units.front().position = {.x = 60, .y = 35};
    CHECK_FALSE(withinZoneLimits(*session, 1));
}

TEST_CASE_METHOD(Muster, "DeployForce_Should_RespectFlankLimits", "[battle][deployment]")
{
    session->scenario = flankAttack;
    enlist(8, 10);
    REQUIRE(deployForce(session.get(), 0));
    CHECK(withinZoneLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "DeployForce_Should_UseHomeEdge_If_UnitExceedsEveryLimit", "[battle][deployment]")
{
    session->scenario = relief;
    enlist(1, 100);
    session->units.front().side = 1;
    session->armies.at(1).cards.front() = &card;
    REQUIRE(deployForce(session.get(), 1));
    CHECK(session->units.front().position.x >= 55);
}

namespace
{

struct Column : Deployment
{
    UnitType tank{.flags = 0x50U | unit_type_flag::wide};

    void advance(UnitType & type)
    {
        session->zones = deploymentZones(relief, 1);
        session->count = 2;
        session->moveInFormation = true;
        session->formation_width = 2;

        for (Unit & unit : std::span{session->units}.first(2))
        {
            unit = session->units.front();
            unit.unitType = &type;
            unit.position = {.x = 60, .y = 35};
        }

        REQUIRE(placeSelected(session.get(), 35, 35, 0));
    }

    [[nodiscard]] int spacing() const { return session->units.at(1).position.y - session->units.front().position.y; }
};

} // namespace

TEST_CASE_METHOD(Column, "PlaceSelected_Should_KeepInfantryTogether_If_DetachmentMoves", "[battle][deployment]")
{
    advance(infantry);
    CHECK(spacing() == 1);
}

TEST_CASE_METHOD(Column, "PlaceSelected_Should_LeaveGapBetweenLargeVehicles_If_DetachmentMoves", "[battle][deployment]")
{
    advance(tank);
    CHECK(spacing() == 2);
}
