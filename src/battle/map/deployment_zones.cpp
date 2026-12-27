#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/board.hpp"
#include "fl/io/reader.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>

namespace
{

constexpr int north = 0;
constexpr int east = 2;
constexpr int south = 4;

// Quick Battle codes hold the battle type in the top digit and the edge below it.
constexpr int firstQuickCode = 0x1000;
constexpr unsigned typeMask = 0xf000U;
constexpr unsigned edgeMask = 0xf00U;
constexpr int assault = 0x2000;
constexpr int flankAttack = 0x3000;
constexpr int relief = 0x4000;

constexpr int westEdge = 0x100;
constexpr int northEdge = 0x300;
constexpr int southEdge = 0x400;
constexpr int westRegion = 0x329;
constexpr int northRegion = 0x32a;
constexpr int southRegion = 0x32b;

constexpr int flankLimit = 25;
constexpr int reliefEdgeLimit = 85;
constexpr int reliefCenterLimit = 25;

// Indexed by half the army's facing: north, east, south, west.
using EdgeAreas = std::array<Rect, 4>;

constexpr EdgeAreas edgeAreas = {
    {
        {.x = 0, .y = 55, .w = 70, .h = 15},
        {.x = 0, .y = 0, .w = 15, .h = 70},
        {.x = 0, .y = 0, .w = 70, .h = 15},
        {.x = 55, .y = 0, .w = 15, .h = 70},
    },
};

constexpr EdgeAreas assaultDefense = {
    {
        {.x = 0, .y = 25, .w = 70, .h = 45},
        {.x = 0, .y = 0, .w = 45, .h = 70},
        {.x = 0, .y = 0, .w = 70, .h = 45},
        {.x = 25, .y = 0, .w = 45, .h = 70},
    },
};

// The defender gives up both corners to the flanking zones.
constexpr EdgeAreas flankDefense = {
    {
        {.x = 10, .y = 55, .w = 50, .h = 15},
        {.x = 0, .y = 10, .w = 15, .h = 50},
        {.x = 10, .y = 0, .w = 50, .h = 15},
        {.x = 55, .y = 10, .w = 15, .h = 50},
    },
};

// Zones on the left and right map edges face away from the battle, as in the original.
constexpr std::array<std::array<DeploymentZone, 2>, 4> flanks = {
    {
        {
            {
                {.area = {.x = 0, .y = 0, .w = 10, .h = 20}, .facing = board::west, .percentLimit = flankLimit},
                {.area = {.x = 60, .y = 0, .w = 10, .h = 20}, .facing = east, .percentLimit = flankLimit},
            },
        },
        {
            {
                {.area = {.x = 50, .y = 0, .w = 20, .h = 10}, .facing = south, .percentLimit = flankLimit},
                {.area = {.x = 50, .y = 60, .w = 20, .h = 10}, .facing = north, .percentLimit = flankLimit},
            },
        },
        {
            {
                {.area = {.x = 0, .y = 50, .w = 10, .h = 20}, .facing = board::west, .percentLimit = flankLimit},
                {.area = {.x = 60, .y = 50, .w = 10, .h = 20}, .facing = east, .percentLimit = flankLimit},
            },
        },
        {
            {
                {.area = {.x = 0, .y = 0, .w = 20, .h = 10}, .facing = south, .percentLimit = flankLimit},
                {.area = {.x = 0, .y = 60, .w = 20, .h = 10}, .facing = north, .percentLimit = flankLimit},
            },
        },
    },
};

constexpr Rect reliefCenter = {.x = 25, .y = 25, .w = 20, .h = 20};

} // namespace

const DeploymentZone * DeploymentZones::find(int x, int y) const noexcept
{
    const auto zones = active();
    const auto match = std::ranges::find_if(zones, [x, y](const DeploymentZone & zone) { return zone.contains(x, y); });
    return match != zones.end() ? &*match : nullptr;
}

/* Campaign IDs select the same opposing edges as the edge digit in Quick Battle,
   but are not themselves bit fields. */
int deploymentFacing(int scenario, int side)
{
    int facing = east;

    switch (scenario < firstQuickCode ? scenario : binary::masked(scenario, edgeMask))
    {
        case westRegion:
        case westEdge:
            facing = board::west;
            break;

        case northRegion:
        case northEdge:
            facing = south;
            break;

        case southRegion:
        case southEdge:
            facing = north;
            break;

        default:
            break;
    }

    return side != 0 ? board::opposite(facing) : facing;
}

Rect deploymentStrip(int facing, int position, int allies)
{
    constexpr int tiles = 70;

    // The gaps between the strips are the original's.
    if ((allies < 2) || (allies > 3))
    {
        return {.x = 0, .y = 0, .w = tiles, .h = tiles};
    }

    const int pitch = allies == 2 ? 35 : 23;
    const bool rows = (facing == east) || (facing == board::west);
    return rows ? Rect{.x = 0, .y = pitch * position, .w = tiles, .h = pitch - 1}
                : Rect{.x = pitch * position, .y = 0, .w = pitch - 1, .h = tiles};
}

DeploymentZones deploymentZones(int scenario, int side)
{
    const int facing = deploymentFacing(scenario, side);
    const auto edge = static_cast<size_t>(facing) / 2;
    const int type = scenario < firstQuickCode ? 0 : binary::masked(scenario, typeMask);
    const bool defender = side != 0;

    DeploymentZones zones{
        .entries = {{{.area = edgeAreas.at(edge), .facing = facing, .percentLimit = DeploymentZone::unlimited}}},
        .count = 1,
    };
    DeploymentZone & home = zones.entries.front();

    if ((type == assault) && defender)
    {
        home.area = assaultDefense.at(edge);
    }
    else if ((type == flankAttack) && defender)
    {
        home.area = flankDefense.at(edge);
    }
    else if (type == flankAttack)
    {
        std::ranges::copy(flanks.at(edge), std::next(zones.entries.begin()));
        zones.count += flanks.at(edge).size();
    }
    else if ((type == relief) && defender)
    {
        /* The original forgets the center's facing when the attacker starts on the right
           and reuses the previous battle's. Treat all four edges alike. */
        home.percentLimit = reliefEdgeLimit;
        zones.entries.at(1) = {.area = reliefCenter, .facing = facing, .percentLimit = reliefCenterLimit};
        zones.count = 2;
    }

    return zones;
}
