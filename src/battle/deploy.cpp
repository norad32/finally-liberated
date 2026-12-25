#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>

namespace deploy_rules
{

constexpr int blockedCost = 254;
constexpr int inwardWeight = 8;
constexpr int openTerrain = 6;
constexpr int terrainBonus = 25;
constexpr int neighborRadius = 8;
constexpr int positionWeight = 50;
constexpr int nearbyBonus = 7;
constexpr int outerRadius = 15;
constexpr int middleRadius = 10;
constexpr int objectiveRadius = 5;
constexpr int centerWeight = 21;
constexpr int minimumWeight = 12;
constexpr unsigned visible = 128U;
constexpr unsigned variableSpeed = 0x1000U;
constexpr unsigned immobilized = 0x8000U;
constexpr unsigned damagedDrive = 0x4000U;
constexpr unsigned resetOrders = 0xf0080U;
constexpr unsigned initialOrders = 0x30000U;
constexpr int clearance = 32;
constexpr int groundAltitude = 48;
constexpr int occupancyPenalty = 30;
constexpr int encodedScenario = 0x1000;
constexpr unsigned edgeMask = 0xf00U;
constexpr int westScenario = 0x329;
constexpr int westEdge = 0x100;
constexpr int northScenario = 0x32a;
constexpr int northEdge = 0x300;
constexpr int southScenario = 0x32b;
constexpr int southEdge = 0x400;
constexpr int firstRegional = 0x2100;
constexpr int lastRegional = 0x2400;
constexpr int objectiveSlots = 16;
constexpr int halfMarker = 1000;
constexpr int pointsPerMarker = 2000;

} // namespace deploy_rules

namespace
{

bool inside(Rect rect, int x, int y)
{
    return (x >= rect.x) && (y >= rect.y) && (x < rect.x + rect.w) && (y < rect.y + rect.h);
}

/* A zero-length move still checks live occupancy. */
bool available(const Session * session, const Unit * unit, int x, int y)
{
    return inside(session->zone, x, y) && (placementCost(session, unit, x, y, true) < deploy_rules::blockedCost);
}

void scoreTerrain(const Unit * sample, const Session * session, int x, int y, int side, int & value)
{
    value = value < 0 ? 0 : value * deploy_rules::inwardWeight;
    const int terrain = board::terrainKind(mapCell(&session->map, x, y)->terrain);

    if ((terrain == 1) || (terrain == 3) || (terrain == deploy_rules::openTerrain))
    {
        value += deploy_rules::terrainBonus;
    }

    int nearby = 0;

    for (int i = session->count - 1; i >= 0; i--)
    {
        const Position position = session->units.at(i).position;

        if ((position.y < 0) || (session->units.at(i).side != side) || (&session->units.at(i) == sample))
        {
            continue;
        }

        const int distance = staggeredDistance(x, y, position.x, position.y);

        if (distance > deploy_rules::neighborRadius)
        {
            continue;
        }

        if (distance <= 1)
        {
            value -= deploy_rules::positionWeight;
        }
        else if (nearby < 3)
        {
            value += deploy_rules::nearbyBonus;
        }

        nearby++;
    }

    const Region * region = battleRegion(session);

    for (uint32_t i = 0; i < region->objective_count; i++)
    {
        const int distance = staggeredDistance(
            x, y, static_cast<int32_t>(region->objectives.at(i).front()), static_cast<int32_t>(region->objectives.at(i).at(1)));

        if (((session->flags & match_flag::quickBattle) == 0) ||
            (session->objective_owner.at(i) != session->faction.at(side) - faction_id::imperial))
        {
            if (distance <= deploy_rules::outerRadius)
            {
                value += deploy_rules::positionWeight;
            }

            if (distance <= deploy_rules::middleRadius)
            {
                value += deploy_rules::positionWeight;
            }
        }

        if (distance <= deploy_rules::objectiveRadius)
        {
            value += deploy_rules::positionWeight;
        }
    }
}

/* Rank from the selected edge. The first Quick Battle detachment can create a friendly
   objective before the next type is scored. */
int score(const Session * session, const Unit * sample, int x, int y, int radius, int minimum, std::span<uint8_t> seen)
{
    const int side = sample->side;
    int value = deploy_rules::centerWeight - abs(((binary::masked(session->zone_facing, 2U) != 0) ? x : y) - board::wildcard);
    scoreTerrain(sample, session, x, y, side, value);

    if (value >= deploy_rules::minimumWeight)
    {
        const int area = tileSight(&session->map, x, y, radius, minimum, seen.data());

        if (area != 0)
        {
            int visible = 0;

            for (int i = 0; i < session->map.width * session->map.height; i++)
            {
                if (binary::masked(storage::at(seen, i), deploy_rules::visible) != 0)
                {
                    visible++;
                }
            }

            value += board::percent * visible / area;
            value += visibleThreat(session, side, seen.data());
        }
    }

    return std::clamp(value / 2, 0, UINT8_MAX);
}

} // namespace

/* The undamaged ground units in training have up to four banks. The third is a single-use
   mount and never allows Snap Fire. */
void refreshAllowance(Unit * unit, int round, Random * rng)
{
    const UnitType * unitType = unit->unitType;
    const std::array<int, 4> slots = {{0, unitType->split, unitType->mount.front(), unitType->mount.at(1)}};
    unit->uses = 0;

    if (round == 1)
    {
        unit->flags |= weapon_bank::nibble << binary::highByteShift;
        unit->snapFireShots = 0;
    }

    for (int i = 0; i < 4; i++)
    {
        const int index = slots.at(i);
        const Weapon * weapon = unitWeapon(unit, index);

        if (((i != 0) && (index == 0)) || (weapon == nullptr) || ((unit->disabled_slots & binary::bit(index)) != 0U))
        {
            continue;
        }

        const unsigned kind = weapon->flags >> 24U;
        const unsigned ready = binary::bit(static_cast<int>(binary::highByteShift) + i);

        if (((kind & 4U) != 0U) && ((unit->flags & ready) == 0U))
        {
            unit->flags |= ready;
            continue;
        }

        const int limited =
            static_cast<int>((i == 2) || ((unit->disabled_slots & 0x4000U) != 0U) || ((unitType->flags & 0x4000U) != 0U) ||
                             (((kind & 0x20U) != 0U) && ((kind & 0xc0U) == 0U)));
        unit->uses =
            static_cast<int>(static_cast<unsigned>(unit->uses) | (((limited != 0) ? 1U : 2U) << weapon_bank::shift(i)));

        if ((limited == 0) && (round == 1))
        {
            unit->snapFireShots = static_cast<int>(static_cast<unsigned>(unit->snapFireShots) | (1U << weapon_bank::shift(i)));
        }
    }

    unit->movement = unitType->speed * 2;

    if ((round != 0) && ((unitType->flags & deploy_rules::variableSpeed) != 0U))
    {
        unit->movement += (battleDrawAt(rng, "update_pose:1") % board::dieSides) + 1;
    }

    if ((unit->disabled_slots & deploy_rules::immobilized) != 0U)
    {
        unit->movement = 0;
    }
    else if ((unit->disabled_slots & deploy_rules::damagedDrive) != 0U)
    {
        unit->movement /= 2;
    }

    unit->flags = (unit->flags & ~deploy_rules::resetOrders) | deploy_rules::initialOrders;
    unit->engagements = 0;
}

/* Aircraft start three levels up. Only obstructions above their current altitude raise
   them again. */
namespace
{

void placeAircraft(const Session * session, Unit * unit)
{
    if ((unit->flags & unit_flag::aircraft) == 0U)
    {
        return;
    }

    const Cell * cell = mapCell(&session->map, unit->position.x, unit->position.y);
    const int floor = binary::masked(cell->feature, 0xf0U);

    if (floor > unit->altitude)
    {
        unit->flight_floor = floor;
        unit->altitude = floor + deploy_rules::clearance;
    }
}

bool placeUnit(const Session * session, Unit * unit, std::span<uint8_t> scores)
{
    int best = -1;
    Position chosen = {};

    for (int x = 0; x < session->map.width; x++)
    {
        for (int y = 0; y < session->map.height - (2 * map_limits::rowBias); y++)
        {
            const int points = storage::at(scores, (x * session->map.height) + y + map_limits::rowBias);

            if ((points > best) && available(session, unit, x, y))
            {
                best = points;
                chosen = Position{.x = x, .y = y, .facing = board::standing(session->zone_facing)};
            }
        }
    }

    if (best < 0)
    {
        return false;
    }

    unit->position = chosen;

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        /* Placement overwrites the altitude but retains the flight floor calculated at
           construction. */
        unit->flight_floor = binary::masked(mapCell(&session->map, 0, 0)->feature, board::heightMask);
        unit->altitude = deploy_rules::groundAltitude;
        placeAircraft(session, unit);
    }

    if ((unit->side != session->owner) && !session->hotseat && (squadSize(unit->unitType) == board::squadMembers) &&
        !session->map.city)
    {
        const int ground = board::terrainKind(mapCell(&session->map, chosen.x, chosen.y)->terrain);
        unit->covered = (ground != 2) && (ground != deploy_rules::openTerrain);
    }

    refreshAllowance(unit, 0, nullptr);
    unit->flags |= unit_flag::cargo;

    for (int d = 0; d < board::directions; d++)
    {
        const int x = chosen.x + step_x.at(d);
        const int y = chosen.y + step_y.at(binary::parity(chosen.x)).at(d);

        if ((x <= 0) || (mapCell(&session->map, x, y) == nullptr))
        {
            continue;
        }

        uint8_t * v = &storage::at(scores, (x * session->map.height) + y + map_limits::rowBias);
        *v = *v > deploy_rules::occupancyPenalty ? *v - deploy_rules::occupancyPenalty : 0;
    }

    storage::at(scores, (chosen.x * session->map.height) + chosen.y + map_limits::rowBias) = 0;
    return true;
}

} // namespace

bool deployTraining(Session * session)
{
    return deployForce(session, 0);
}

/* Campaign IDs select the same opposing edges as the high scenario byte in Quick Battle,
   but are not themselves bit fields. */
int deploymentFacing(int scenario, int side)
{
    int facing = 2;

    switch (scenario < deploy_rules::encodedScenario ? scenario : binary::masked(scenario, deploy_rules::edgeMask))
    {
        case deploy_rules::westScenario:
        case deploy_rules::westEdge:
            facing = board::west;
            break;

        case deploy_rules::northScenario:
        case deploy_rules::northEdge:
            facing = 4;
            break;

        case deploy_rules::southScenario:
        case deploy_rules::southEdge:
            facing = 0;
            break;

        default:
            break;
    }

    return side != 0 ? board::opposite(facing) : facing;
}

Position playerEdge(const Session * session, int side)
{
    static const std::array<Position, 4> anchor = {
        {
            {.x = 35, .y = 68, .facing = 0},
            {.x = 1, .y = 35, .facing = 0},
            {.x = 35, .y = 1, .facing = 0},
            {.x = 68, .y = 35, .facing = 0},
        },
    };
    return anchor.at(deploymentFacing(session->scenario, side) / 2);
}

namespace
{

void stageEdge(Session * session, int side)
{
    static const std::array<Rect, 4> edges = {
        {
            {.x = 0, .y = 55, .w = 70, .h = 15},
            {.x = 0, .y = 0, .w = 15, .h = 70},
            {.x = 0, .y = 0, .w = 70, .h = 15},
            {.x = 55, .y = 0, .w = 15, .h = 70},
        },
    };
    session->zone_facing = deploymentFacing(session->scenario, side);
    session->zone = edges.at(session->zone_facing / 2);

    if ((side != 0) && (session->scenario >= deploy_rules::firstRegional) && (session->scenario <= deploy_rules::lastRegional))
    {
        static const std::array<Rect, 4> defense = {
            {
                {.x = 0, .y = 25, .w = 70, .h = 45},
                {.x = 0, .y = 0, .w = 45, .h = 70},
                {.x = 0, .y = 0, .w = 70, .h = 45},
                {.x = 25, .y = 0, .w = 45, .h = 70},
            },
        };
        session->zone = defense.at(session->zone_facing / 2);
    }
}

} // namespace

namespace
{

void chooseDetachment(const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                      std::array<bool, map_limits::detachmentSlots> & pending,
                      int & detachment)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (pending.at(i) && ((detachment < 0) || (cards.at(i)->price < cards.at(detachment)->price)))
        {
            detachment = i;
        }
    }
}

void chooseCard(const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                std::array<bool, map_limits::detachmentSlots> & pending,
                const DetachmentCard * card)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (cards.at(i) == card)
        {
            pending.at(i) = false;
        }
    }
}

void scorePositions(const Session * session,
                    const Map * map,
                    std::span<uint8_t> scores,
                    std::span<uint8_t> seen,
                    const Unit * unit,
                    int radius,
                    int minimum)
{
    for (int x = 0; x < map->width; x++)
    {
        for (int y = 0; y < map->height - (2 * map_limits::rowBias); y++)
        {
            if (available(session, unit, x, y))
            {
                storage::at(scores, (x * map->height) + y + map_limits::rowBias) =
                    score(session, unit, x, y, radius, minimum, seen);
            }
        }
    }
}

bool deployMatchingUnits(Session * session,
                         int side,
                         std::span<uint8_t> scores,
                         int & markers,
                         const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                         const DetachmentCard * card,
                         const Unit * unit,
                         int & lastDetachment)
{
    for (int j = 0; j < session->count; j++)
    {
        Unit * candidate = &session->units.at(j);

        if ((candidate->side != side) || (cards.at(candidate->detachment) != card) || (candidate->unitType != unit->unitType))
        {
            continue;
        }

        if (!placeUnit(session, candidate, scores))
        {
            return false;
        }

        session->placement_progress++;

        if (((session->flags & match_flag::quickBattle) != 0) && (markers != 0) && (lastDetachment != candidate->detachment) &&
            (session->skirmish.objective_count < deploy_rules::objectiveSlots))
        {
            const auto index = session->skirmish.objective_count++;
            session->skirmish.objectives.at(index).front() = candidate->position.x;
            session->skirmish.objectives.at(index).at(1) = candidate->position.y;
            session->objective_owner.at(index) = session->faction.at(side) - faction_id::imperial;
            markers--;
        }

        lastDetachment = candidate->detachment;
    }

    return true;
}

} // namespace

bool deployForce(Session * session, int side)
{
    stageEdge(session, side);
    session->placement_progress = 0;
    session->formation_width = 2;
    Map * map = &session->map;
    const int size = map->width * map->height;
    storage::Buffer<uint8_t> buffer{2 * static_cast<size_t>(size)};

    if (!buffer)
    {
        return false;
    }

    const auto scores = buffer.view().first(size);
    const auto seen = buffer.view().last(size);

    /* Only manual deployment paints the zone. Painting it during automatic placement would
       replace saved building flags on the opposing edge. */
    if ((side == session->owner) || session->hotseat)
    {
        for (int i = 0; i < size; i++)
        {
            map->cells.at(i).outside = !inside(session->zone, i / map->height, (i % map->height) - map_limits::rowBias);
        }

        markObjects(map);
    }

    const int points = (side != 0) ? session->enemy_points : session->points;
    int markers = (points + deploy_rules::halfMarker) / deploy_rules::pointsPerMarker;

    if (markers == 0)
    {
        markers = 1;
    }

    const auto & cards = ((side != 0) ? session->opponent : session->local);
    /* Ties favor the first detachment. All copies of the same card share a score map for each
       distinct unit type. */
    std::array<bool, map_limits::detachmentSlots> pending{};

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        pending.at(i) = (cards.at(i) != nullptr) && ((session->detachmentFlags.at(side).at(i) & unit_flag::destroyed) == 0U);
    }

    for (;;)
    {
        int detachment = -1;

        chooseDetachment(cards, pending, detachment);

        if (detachment < 0)
        {
            break;
        }

        const DetachmentCard * card = cards.at(detachment);

        chooseCard(cards, pending, card);

        for (int i = 0; i < session->count; i++)
        {
            const Unit * unit = &session->units.at(i);

            if ((unit->side != side) || (unit->detachment != detachment) || ((unit->flags & unit_flag::cargo) != 0U))
            {
                continue;
            }

            int radius{};
            int minimum{};
            weaponBounds(unit, &radius, &minimum);
            memset(scores.data(), 0, scores.size());

            scorePositions(session, map, scores, seen, unit, radius, minimum);

            int lastDetachment = -1;

            if (!deployMatchingUnits(session, side, scores, markers, cards, card, unit, lastDetachment))
            {
                return false;
            }
        }
    }

    return true;
}

bool canPlace(const Session * session, int x, int y)
{
    const Unit * unit = &session->units.at(session->selected);
    const Unit * other = routeBlocker(session, unit, x, y);

    if ((other != nullptr) && session->moveInFormation && (other->side == unit->side) &&
        (other->detachment == unit->detachment))
    {
        return inside(session->zone, x, y);
    }

    return available(session, unit, x, y);
}

namespace
{

void stride(int dir, int * x, int * y)
{
    *x = step_x.at(dir) * (1 + binary::parity(dir));
    *y = step_y.front().at(dir) + ((binary::parity(dir) != 0) ? step_y.at(1).at(dir) : 0);
}

} // namespace

namespace
{

bool placeFormation(Session * session, int x, int y, int dir, const Unit * first)
{
    std::array<Position, record_size::unitsPerCard> saved{};
    int n = 0;

    for (; (n < board::unitsPerCard) && (session->selected + n < session->count); n++)
    {
        if ((session->units.at(session->selected + n).side != first->side) ||
            (session->units.at(session->selected + n).detachment != first->detachment))
        {
            break;
        }

        saved.at(n) = session->units.at(session->selected + n).position;
        session->units.at(session->selected + n).position = Position{.x = 0, .y = -3, .facing = 0};
    }

    int dx{};
    int dy{};
    int rx{};
    int ry{};
    stride(binary::masked((dir + 4), board::directionMask), &dx, &dy);
    stride(binary::masked((dir + 2), 3U), &rx, &ry);

    for (int i = 0; i < n; i++)
    {
        const int row = i / session->formation_width;
        const int column = i % session->formation_width;
        const int tx = x + (row * rx) + (column * dx);
        const int ty = y + (row * ry) + (column * dy);

        if (available(session, &session->units.at(session->selected + i), tx, ty))
        {
            session->units.at(session->selected + i).position = Position{.x = tx, .y = ty, .facing = board::standing(dir)};
        }
    }

    for (int i = 0; i < n; i++)
    {
        if (session->units.at(session->selected + i).position.y >= 0)
        {
            continue;
        }

        for (int j = -1; j < n; j++)
        {
            const Position position = saved.at(j < 0 ? i : j);

            if (available(session, &session->units.at(session->selected + i), position.x, position.y))
            {
                session->units.at(session->selected + i).position =
                    Position{.x = position.x, .y = position.y, .facing = board::standing(dir)};
                break;
            }
        }

        if (session->units.at(session->selected + i).position.y < 0)
        {
            for (int j = 0; j < n; j++)
            {
                session->units.at(session->selected + j).position = saved.at(j);
            }

            return false;
        }
    }

    for (int i = 0; i < n; i++)
    {
        placeAircraft(session, &session->units.at(session->selected + i));
    }

    return true;
}

} // namespace

/* Vacate the entire detachment before testing offsets. An unavailable cell falls back to
   the unit's old position, then the others' positions. */
bool placeSelected(Session * session, int x, int y, int dir)
{
    Unit * first = &session->units.at(session->selected);

    if (!inside(session->zone, x, y))
    {
        return false;
    }

    if (!session->moveInFormation)
    {
        if (!available(session, first, x, y))
        {
            return false;
        }

        first->position = Position{.x = x, .y = y, .facing = board::standing(dir)};
        placeAircraft(session, first);
        return true;
    }

    return placeFormation(session, x, y, dir, first);
}
