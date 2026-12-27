#include "battle/ai/threat.hpp"
#include "battle/deployment/placement.hpp"
#include "battle/map/map.hpp"
#include "battle/map/sight.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/travel_cost.hpp"
#include "battle/units/weapons.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <ranges>
#include <span>

namespace deploy_rules
{

constexpr int firstVehicleKind = 4;
constexpr int lastVehicleKind = 7;
constexpr int centerWeight = 21;
constexpr int minimumWeight = 12;
constexpr unsigned initialOrders = unit_flag::moveOrFire | unit_flag::fireAndMove;
constexpr unsigned resetOrders = initialOrders | unit_flag::withdrawing | unit_flag::inCloseCombat | unit_flag::cargo;
constexpr int clearance = 32;
constexpr int groundAltitude = 48;
constexpr int occupancyPenalty = 30;
constexpr int halfMarker = 1000;
constexpr int pointsPerMarker = 2000;

} // namespace deploy_rules

namespace
{

// Automatic placement keeps each limited zone within its share of the army.
class ZoneBudget
{
public:
    ZoneBudget(const DeploymentZones & zones, int armyPoints) : zones_{zones}
    {
        for (size_t i = 0; i < zones_.count; i++)
        {
            remaining_.at(i) = zones_.entries.at(i).percentLimit * armyPoints / board::percent;
        }
    }

    [[nodiscard]] bool affords(int x, int y, int price) const
    {
        for (size_t i = 0; i < zones_.count; i++)
        {
            if (zones_.entries.at(i).contains(x, y) && affords(i, price))
            {
                return true;
            }
        }

        return false;
    }

    // Returns true if the zone can no longer take another unit of this type.
    [[nodiscard]] bool spend(int x, int y, int price)
    {
        for (size_t i = 0; i < zones_.count; i++)
        {
            if (zones_.entries.at(i).contains(x, y))
            {
                remaining_.at(i) -= price;
                return !affords(i, price);
            }
        }

        return false;
    }

private:
    [[nodiscard]] bool affords(size_t zone, int price) const
    {
        return (zones_.entries.at(zone).percentLimit == DeploymentZone::unlimited) || (price <= remaining_.at(zone));
    }

    DeploymentZones zones_;
    std::array<int, DeploymentZones::capacity> remaining_{};
};

struct Placement
{
    std::span<uint8_t> scores;
    ZoneBudget budget;
    Rect strip;
    Random * rng;
    bool ready;

    [[nodiscard]] bool allows(int x, int y, int price) const
    {
        return (x >= strip.x) && (y >= strip.y) && (x < strip.x + strip.w) && (y < strip.y + strip.h) &&
               budget.affords(x, y, price);
    }
};

/* A zero-length move still checks live occupancy. */
bool available(const MatchState * session, const Unit * unit, int x, int y)
{
    return session->zones.contains(x, y) && (placementCost(session, unit, x, y, true) < placement_rules::blockedCost);
}

} // namespace

int spacingScore(const MatchState & session, const Unit & unit, Position position, uint32_t ignored)
{
    constexpr int neighborRadius = 8;
    constexpr int nearbyBonus = 7;
    int score = 0;
    int nearby = 0;

    // Direct neighbours use up the same three places, so the order matters.
    for (const Unit & other : std::span{session.units}.first(session.count) | std::views::reverse)
    {
        if ((&other == &unit) || (other.side != unit.side) || (other.position.y < 0) || ((other.flags & ignored) != 0U))
        {
            continue;
        }

        const int distance = staggeredDistance(position.x, position.y, other.position.x, other.position.y);

        if (distance > neighborRadius)
        {
            continue;
        }

        if (distance <= 1)
        {
            score -= placement_rules::positionWeight;
        }
        else if (nearby < 3)
        {
            score += nearbyBonus;
        }

        nearby++;
    }

    return score;
}

namespace
{

void scoreTerrain(const Unit * sample, const MatchState * session, int x, int y, int side, int & value)
{
    value = value < 0 ? 0 : value * placement_rules::inwardWeight;
    const int terrain = board::terrainKind(mapCell(&session->map, x, y)->terrain);

    if ((terrain == 1) || (terrain == 3) || (terrain == board::buildingTerrain))
    {
        value += placement_rules::terrainBonus;
    }

    value += spacingScore(*session, *sample, {.x = x, .y = y}, 0);
    const Region * region = battleRegion(session);

    for (uint32_t i = 0; i < region->objective_count; i++)
    {
        const int distance = staggeredDistance(
            x, y, static_cast<int32_t>(region->objectives.at(i).front()), static_cast<int32_t>(region->objectives.at(i).at(1)));

        if (((session->flags & match_flag::quickBattle) == 0) ||
            (session->objective_owner.at(i) != session->armies.at(side).faction - faction_id::imperial))
        {
            if (distance <= placement_rules::outerRadius)
            {
                value += placement_rules::positionWeight;
            }

            if (distance <= placement_rules::middleRadius)
            {
                value += placement_rules::positionWeight;
            }
        }

        if (distance <= placement_rules::objectiveRadius)
        {
            value += placement_rules::positionWeight;
        }
    }
}

/* Rank from the selected edge. The first Quick Battle detachment can create a friendly
   objective before the next type is scored. */
int score(const MatchState * session, const Unit * sample, int x, int y, int radius, int minimum, std::span<uint8_t> seen)
{
    const int side = sample->side;
    int value = deploy_rules::centerWeight -
                abs(((binary::masked(session->zones.entries.front().facing, 2U) != 0) ? x : y) - board::wildcard);
    scoreTerrain(sample, session, x, y, side, value);

    if (value >= deploy_rules::minimumWeight)
    {
        const int area = tileSight(&session->map, x, y, radius, minimum, seen.data());

        if (area != 0)
        {
            int visible = 0;

            for (int i = 0; i < session->map.width * session->map.height; i++)
            {
                if (binary::masked(storage::at(seen, i), board::visibleTile) != 0)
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

/* The undamaged ground units in the tutorial have up to four banks. The third is a single-use
   mount and never allows Snap Fire. */
void refreshAllowance(Unit * unit, int round, std::optional<Dice> dice)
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

        const int limited = static_cast<int>((i == 2) || ((unit->disabled_slots & drive_flag::damaged) != 0U) ||
                                             ((unitType->flags & unit_type_flag::strikeCraft) != 0U) ||
                                             (((kind & 0x20U) != 0U) && ((kind & 0xc0U) == 0U)));
        unit->uses =
            static_cast<int>(static_cast<unsigned>(unit->uses) | (((limited != 0) ? 1U : 2U) << weapon_bank::shift(i)));

        if ((limited == 0) && (round == 1))
        {
            unit->snapFireShots = static_cast<int>(static_cast<unsigned>(unit->snapFireShots) | (1U << weapon_bank::shift(i)));
        }
    }

    unit->movement = unitType->speed * 2;

    if (dice && ((unitType->flags & unit_type_flag::variableSpeed) != 0U))
    {
        unit->movement += (dice->roll("update_pose:1") % board::dieSides) + 1;
    }

    if ((unit->disabled_slots & drive_flag::destroyed) != 0U)
    {
        unit->movement = 0;
    }
    else if ((unit->disabled_slots & drive_flag::damaged) != 0U)
    {
        unit->movement /= 2;
    }

    unit->flags = (unit->flags & ~deploy_rules::resetOrders) | deploy_rules::initialOrders;
    unit->engagements = 0;
}

namespace
{

/* Aircraft start three levels up. Only obstructions above their current altitude raise
   them again. */
void placeAircraft(const MatchState * session, Unit * unit)
{
    if ((unit->flags & unit_flag::aircraft) == 0U)
    {
        return;
    }

    const Cell * cell = mapCell(&session->map, unit->position.x, unit->position.y);
    const int floor = binary::masked(cell->feature, board::heightMask);

    if (floor > unit->altitude)
    {
        unit->flight_floor = floor;
        unit->altitude = floor + deploy_rules::clearance;
    }
}

void clearZone(const Map & map, std::span<uint8_t> scores, const Rect & area)
{
    for (int x = area.x; x < area.x + area.w; x++)
    {
        for (int y = area.y; y < area.y + area.h; y++)
        {
            storage::at(scores, cellIndex(map, x, y)) = 0;
        }
    }
}

/* A tile scores zero if it is poor or its zone is full. The original then took the first free
   tile on the map, even outside the zones. Fall back to the army's own edge first. */
int placementRank(const MatchState & session, int points, int x, int y)
{
    if (points > 0)
    {
        return points + 1;
    }

    return static_cast<int>(session.zones.entries.front().contains(x, y));
}

bool placeUnit(MatchState * session, Unit * unit, Placement & placement)
{
    const auto scores = placement.scores;
    int best = -1;
    Position chosen = {};

    for (int x = 0; x < session->map.width; x++)
    {
        for (int y = 0; y < session->map.height - (2 * map_limits::rowBias); y++)
        {
            const int rank = placementRank(*session, storage::at(scores, cellIndex(session->map, x, y)), x, y);

            if ((rank > best) && available(session, unit, x, y))
            {
                best = rank;
                chosen = Position{.x = x, .y = y, .facing = board::standing(session->zones.find(x, y)->facing)};
            }
        }
    }

    if (best < 0)
    {
        return false;
    }

    unit->position = chosen;
    unit->unplaced = false;

    if (placement.budget.spend(chosen.x, chosen.y, unit->unitType->price))
    {
        clearZone(session->map, scores, session->zones.find(chosen.x, chosen.y)->area);
    }

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        /* Placement overwrites the altitude but retains the flight floor calculated at
           construction. */
        unit->flight_floor = binary::masked(mapCell(&session->map, 0, 0)->feature, board::heightMask);
        unit->altitude = deploy_rules::groundAltitude;
        placeAircraft(session, unit);
    }

    if (!isHuman(*session, unit->side) && (squadSize(unit->unitType) == board::squadMembers) && !session->map.city)
    {
        const int ground = board::terrainKind(mapCell(&session->map, chosen.x, chosen.y)->terrain);
        unit->dugIn = (ground != 2) && (ground != board::buildingTerrain);
    }

    if (placement.rng != nullptr)
    {
        scatterSquadMembers(*session, *unit, CosmeticRandom{*placement.rng});
    }

    const bool rollsMovement = placement.ready && (placement.rng != nullptr);
    refreshAllowance(unit, 0, rollsMovement ? std::optional{Dice{*placement.rng}} : std::nullopt);

    // The other armies get their orders when the battle starts.
    if (!placement.ready)
    {
        unit->flags &= ~deploy_rules::initialOrders;
    }

    unit->flags |= unit_flag::cargo;

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = board::adjacent(chosen, d);

        if ((tile.x <= 0) || (mapCell(&session->map, tile.x, tile.y) == nullptr))
        {
            continue;
        }

        uint8_t * v = &storage::at(scores, cellIndex(session->map, tile.x, tile.y));
        *v = *v > deploy_rules::occupancyPenalty ? *v - deploy_rules::occupancyPenalty : 0;
    }

    storage::at(scores, cellIndex(session->map, chosen.x, chosen.y)) = 0;
    return true;
}

} // namespace

Position playerEdge(const MatchState * session, int side)
{
    static const std::array<Position, 4> anchor = {
        {
            {.x = 35, .y = 68, .facing = 0},
            {.x = 1, .y = 35, .facing = 0},
            {.x = 35, .y = 1, .facing = 0},
            {.x = 68, .y = 35, .facing = 0},
        },
    };
    return anchor.at(deploymentFacing(session->scenario, static_cast<int>(defends(*session, side))) / 2);
}

namespace
{

// The cheapest detachment still waiting, or -1.
int chooseDetachment(const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                     const std::array<bool, map_limits::detachmentSlots> & pending)
{
    int detachment = -1;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (pending.at(i) && ((detachment < 0) || (cards.at(i)->price < cards.at(detachment)->price)))
        {
            detachment = i;
        }
    }

    return detachment;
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

void scorePositions(const MatchState * session,
                    const Map * map,
                    const Placement & placement,
                    std::span<uint8_t> seen,
                    const Unit * unit,
                    int radius,
                    int minimum)
{
    for (int x = 0; x < map->width; x++)
    {
        for (int y = 0; y < map->height - (2 * map_limits::rowBias); y++)
        {
            if (placement.allows(x, y, unit->unitType->price) && available(session, unit, x, y))
            {
                storage::at(placement.scores, cellIndex(*map, x, y)) = score(session, unit, x, y, radius, minimum, seen);
            }
        }
    }
}

bool deployMatchingUnits(MatchState * session,
                         int side,
                         Placement & placement,
                         int & markers,
                         const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                         const DetachmentCard * card,
                         const Unit * unit)
{
    int lastDetachment = -1;

    for (int j = 0; j < session->count; j++)
    {
        Unit * candidate = &session->units.at(j);

        if ((candidate->side != side) || (cards.at(candidate->detachment) != card) || (candidate->unitType != unit->unitType))
        {
            continue;
        }

        if (!placeUnit(session, candidate, placement))
        {
            return false;
        }

        session->placement_progress++;

        if (((session->flags & match_flag::quickBattle) != 0) && (markers != 0) && (lastDetachment != candidate->detachment) &&
            (session->skirmish.objective_count < session->skirmish.objectives.size()))
        {
            const auto index = session->skirmish.objective_count++;
            session->skirmish.objectives.at(index).front() = candidate->position.x;
            session->skirmish.objectives.at(index).at(1) = candidate->position.y;
            session->objective_owner.at(index) = session->armies.at(side).faction - faction_id::imperial;
            markers--;
        }

        lastDetachment = candidate->detachment;
    }

    return true;
}

/* AI armies start on regional positions. These attract allies but must not block
   the tiles until each unit is placed. */
void releaseTiles(MatchState & session, int side)
{
    for (Unit & unit : std::span{session.units}.first(session.count))
    {
        unit.unplaced = (unit.side == side) && ((unit.flags & unit_flag::cargo) == 0U);
    }
}

} // namespace

bool deployForce(MatchState * session, int side, Random * rng, bool sharedTurn)
{
    session->zones = deploymentZones(session->scenario, static_cast<int>(defends(*session, side)));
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

    /* Only manual deployment paints the zones. Painting it during automatic placement would
       replace saved building flags on the opposing edge. */
    if (isHuman(*session, side))
    {
        for (int i = 0; i < size; i++)
        {
            map->cells.at(i).outside = !session->zones.contains(i / map->height, (i % map->height) - map_limits::rowBias);
        }

        markObjects(map);
    }

    const int points = session->armies.at(side).points;
    int markers = (points + deploy_rules::halfMarker) / deploy_rules::pointsPerMarker;

    if (markers == 0)
    {
        markers = 1;
    }

    const auto & cards = session->armies.at(side).cards;
    /* Ties favor the first detachment. All copies of the same card share a score map for each
       distinct unit type. */
    std::array<bool, map_limits::detachmentSlots> pending{};
    int armyPoints = 0;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        pending.at(i) =
            (cards.at(i) != nullptr) && ((session->armies.at(side).detachmentFlags.at(i) & unit_flag::destroyed) == 0U);
        armyPoints += pending.at(i) ? cards.at(i)->price : 0;
    }

    releaseTiles(*session, side);
    const unsigned team = teamMask(*session, side);
    const int position = std::popcount(team & (binary::bit(side) - 1U));
    const Rect strip = deploymentStrip(session->zones.entries.front().facing, position, std::popcount(team));
    Placement placement{
        .scores = scores,
        .budget = {session->zones, armyPoints},
        .strip = strip,
        .rng = rng,
        .ready = sharedTurn || (side == 0),
    };

    for (;;)
    {
        const int detachment = chooseDetachment(cards, pending);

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

            scorePositions(session, map, placement, seen, unit, radius, minimum);

            if (!deployMatchingUnits(session, side, placement, markers, cards, card, unit))
            {
                return false;
            }
        }
    }

    return true;
}

bool withinZoneLimits(const MatchState & session, int side)
{
    std::array<int, DeploymentZones::capacity> points{};
    int total = 0;

    for (const Unit & unit : std::span{session.units}.first(session.count))
    {
        if (unit.side != side)
        {
            continue;
        }

        total += unit.unitType->price;

        // Strike craft wait off the map.
        if ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U)
        {
            continue;
        }

        for (size_t i = 0; i < session.zones.count; i++)
        {
            if (session.zones.entries.at(i).contains(unit.position.x, unit.position.y))
            {
                points.at(i) += unit.unitType->price;
            }
        }
    }

    for (size_t i = 0; i < session.zones.count; i++)
    {
        // Shares round down, so 25.9% still meets a limit of 25%.
        if ((total > 0) && (board::percent * points.at(i) / total > session.zones.entries.at(i).percentLimit))
        {
            return false;
        }
    }

    return true;
}

bool canPlace(const MatchState * session, int x, int y)
{
    const Unit * unit = &session->units.at(session->selected);
    const Unit * other = routeBlocker(session, unit, x, y);

    if ((other != nullptr) && session->moveInFormation && (other->side == unit->side) &&
        (other->detachment == unit->detachment))
    {
        return session->zones.contains(x, y);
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

bool largeVehicle(const Unit & unit)
{
    const int kind = unit_type_flag::kind(unit.unitType->flags);
    return (kind >= deploy_rules::firstVehicleKind) && (kind <= deploy_rules::lastVehicleKind) &&
           ((unit.unitType->flags & unit_type_flag::wide) != 0U);
}

/* Lay out rows behind the first unit. A large vehicle takes two cells,
   both beside its neighbour and behind the row in front of it. */
void arrangeFormation(std::span<Unit> units, int dir, int width)
{
    int dx{};
    int dy{};
    int rx{};
    int ry{};
    stride(binary::masked((dir + 4), board::directionMask), &dx, &dy);
    stride(binary::masked((dir + 2), 3U), &rx, &ry);
    int rowX = 0;
    int rowY = 0;
    int x = 0;
    int y = 0;
    int column = 0;

    for (Unit & unit : units)
    {
        const int cells = largeVehicle(unit) ? 2 : 1;

        if (&unit == &units.front())
        {
            column = 0;
        }
        else if (++column == width)
        {
            column = 0;
            rowX += cells * rx;
            rowY += cells * ry;
            x = rowX;
            y = rowY;
        }
        else
        {
            x += cells * dx;
            y += cells * dy;
        }

        unit.formation_x = static_cast<int16_t>(x);
        unit.formation_y = static_cast<int16_t>(y);
    }
}

bool placeFormation(MatchState * session, int x, int y, int dir, const Unit * first)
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

    arrangeFormation(std::span{session->units}.subspan(static_cast<size_t>(session->selected), static_cast<size_t>(n)),
                     dir,
                     session->formation_width);

    for (int i = 0; i < n; i++)
    {
        Unit & unit = session->units.at(session->selected + i);
        const int tx = x + unit.formation_x;
        const int ty = y + unit.formation_y;

        if (available(session, &unit, tx, ty))
        {
            unit.position = Position{.x = tx, .y = ty, .facing = board::standing(dir)};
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
bool placeSelected(MatchState * session, int x, int y, int dir)
{
    Unit * first = &session->units.at(session->selected);

    if (!session->zones.contains(x, y))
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
