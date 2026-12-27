#include "battle/ai/threat.hpp"
#include "battle/deployment/placement.hpp"
#include "battle/map/map.hpp"
#include "battle/map/sight.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/travel_cost.hpp"
#include "battle/units/weapons.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/formation.hpp"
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

namespace
{

constexpr int centerWeight = 21;
constexpr int minimumWeight = 12;
constexpr unsigned initialOrders = unit_flag::moveOrFire | unit_flag::fireAndMove;
constexpr unsigned resetOrders = initialOrders | unit_flag::withdrawing | unit_flag::inCloseCombat | unit_flag::noOrders;
constexpr int clearance = 32;
constexpr int groundAltitude = 48;
constexpr int occupancyPenalty = 30;
constexpr int halfMarker = 1000;
constexpr int pointsPerMarker = 2000;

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
bool available(const Battlefield & battlefield, const Unit & unit, int x, int y)
{
    return battlefield.zones.contains(x, y) && (placementCost(battlefield, unit, x, y, true) < placement_rules::blockedCost);
}

} // namespace

int spacingScore(const Battlefield & battlefield, const Unit & unit, Position position, uint32_t ignored)
{
    constexpr int neighborRadius = 8;
    constexpr int nearbyBonus = 7;
    int score = 0;
    int nearby = 0;

    // Direct neighbours use up the same three places, so the order matters.
    for (const Unit & other : battlefield.allUnits() | std::views::reverse)
    {
        if ((&other == &unit) || (other.side != unit.side) || (other.position.y < 0) || ((other.flags & ignored) != 0U))
        {
            continue;
        }

        const int distance = staggeredDistance(position, other.position);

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

int terrainScore(const Cell & cell)
{
    const int terrain = board::terrainKind(cell.terrain);
    const bool useful = (terrain == 1) || (terrain == 3) || (terrain == board::buildingTerrain);
    return useful ? placement_rules::terrainBonus : 0;
}

int objectiveScore(const Battlefield & battlefield, int side, Position position, OwnObjectives own)
{
    const Region & region = *battleRegion(battlefield);
    int score = 0;

    for (size_t i = 0; i < region.objectiveCount; i++)
    {
        const auto & objective = region.objectives.at(i);
        const int distance = staggeredDistance(
            position.x, position.y, static_cast<int32_t>(objective.front()), static_cast<int32_t>(objective.at(1)));
        const bool held = battlefield.objectiveOwner.at(i) == battlefield.armies.at(side).faction - faction_id::imperial;

        if (distance <= placement_rules::objectiveRadius)
        {
            score += placement_rules::positionWeight;
        }

        if (held && (own == OwnObjectives::CountLess))
        {
            continue;
        }

        if (distance <= placement_rules::middleRadius)
        {
            score += placement_rules::positionWeight;
        }

        if (distance <= placement_rules::outerRadius)
        {
            score += placement_rules::positionWeight;
        }
    }

    return score;
}

namespace
{

/* Rank from the selected edge. The first Quick Battle detachment can create a friendly
   objective before the next type is scored. */
int score(const Battlefield & battlefield,
          const Unit & sample,
          int x,
          int y,
          int radius,
          int minimum,
          std::span<uint8_t> linesOfSight)
{
    const int side = sample.side;
    int value =
        centerWeight - abs(((binary::masked(battlefield.zones.entries.front().facing, 2U) != 0) ? x : y) - board::wildcard);
    const Position position{.x = x, .y = y};
    const bool quick = (battlefield.flags & session_flag::quickBattle) != 0;
    value = (value < 0 ? 0 : value * placement_rules::inwardWeight) + terrainScore(*mapCell(battlefield.map, x, y)) +
            spacingScore(battlefield, sample, position, 0) +
            objectiveScore(battlefield, side, position, quick ? OwnObjectives::CountLess : OwnObjectives::CountFully);

    if (value >= minimumWeight)
    {
        const int area = tileSight(battlefield.map, x, y, radius, minimum, linesOfSight.data());

        if (area != 0)
        {
            int visible = 0;

            for (int i = 0; i < battlefield.map.width * battlefield.map.height; i++)
            {
                if (binary::masked(storage::at(linesOfSight, i), board::inLineOfSight) != 0)
                {
                    visible++;
                }
            }

            value += board::percent * visible / area;
            value += threatInLineOfSight(battlefield, side, linesOfSight.data());
        }
    }

    return std::clamp(value / 2, 0, UINT8_MAX);
}

} // namespace

// Gives a unit its movement and shots for a round. The third bank is a single-use mount and
// never allows Snap Fire.
void refreshAllowance(Unit & unit, int round, std::optional<Dice> dice)
{
    const UnitType * unitType = unit.unitType;
    unit.uses = 0;

    if (round == 1)
    {
        unit.flags |= weapon_bank::nibble << binary::highByteShift;
        unit.snapFireShots = 0;
    }

    for (int i = 0; i < 4; i++)
    {
        const int index = unitType->firstSlot(i);
        const Weapon * weapon = unitWeapon(unit, index);

        if (((i != 0) && (index == 0)) || (weapon == nullptr) || ((unit.disabledSlots & binary::bit(index)) != 0U))
        {
            continue;
        }

        const unsigned ready = binary::bit(static_cast<int>(binary::highByteShift) + i);

        if (((weapon->flags & weapon_flag::reloads) != 0U) && ((unit.flags & ready) == 0U))
        {
            unit.flags |= ready;
            continue;
        }

        constexpr uint32_t otherClasses = weapon_flag::effectClass | weapon_flag::specialClass;
        const bool barrage = ((weapon->flags & weapon_flag::indirectClass) != 0U) && ((weapon->flags & otherClasses) == 0U);
        const bool singleShot = (i == 2) || ((unit.disabledSlots & drive_flag::damaged) != 0U) ||
                                ((unitType->flags & unit_type_flag::strikeCraft) != 0U) || barrage;
        unit.uses = static_cast<int>(static_cast<unsigned>(unit.uses) | ((singleShot ? 1U : 2U) << weapon_bank::shift(i)));

        if (!singleShot && (round == 1))
        {
            unit.snapFireShots = static_cast<int>(static_cast<unsigned>(unit.snapFireShots) | (1U << weapon_bank::shift(i)));
        }
    }

    unit.movement = unitType->speed * 2;

    if (dice && ((unitType->flags & unit_type_flag::variableSpeed) != 0U))
    {
        unit.movement += (dice->roll("update_pose:1") % board::dieSides) + 1;
    }

    if ((unit.disabledSlots & drive_flag::destroyed) != 0U)
    {
        unit.movement = 0;
    }
    else if ((unit.disabledSlots & drive_flag::damaged) != 0U)
    {
        unit.movement /= 2;
    }

    unit.flags = (unit.flags & ~resetOrders) | initialOrders;
    unit.engagements = 0;
}

namespace
{

/* Aircraft start three levels up. Only obstructions above their current altitude raise
   them again. */
void placeAircraft(const Battlefield & battlefield, Unit & unit)
{
    if (!unit.isAircraft())
    {
        return;
    }

    const Cell * cell = mapCell(battlefield.map, unit.position.x, unit.position.y);
    const int floor = binary::masked(cell->feature, board::heightMask);

    if (floor > unit.altitude)
    {
        unit.flightFloor = floor;
        unit.altitude = floor + clearance;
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
int placementRank(const Battlefield & battlefield, int points, int x, int y)
{
    if (points > 0)
    {
        return points + 1;
    }

    return static_cast<int>(battlefield.zones.entries.front().contains(x, y));
}

bool placeUnit(Battlefield & battlefield, Unit & unit, Placement & placement)
{
    const auto scores = placement.scores;
    int best = -1;
    Position chosen = {};

    for (int x = 0; x < battlefield.map.width; x++)
    {
        for (int y = 0; y < battlefield.map.height - (2 * map_limits::rowBias); y++)
        {
            const int rank = placementRank(battlefield, storage::at(scores, cellIndex(battlefield.map, x, y)), x, y);

            if ((rank > best) && available(battlefield, unit, x, y))
            {
                best = rank;
                chosen = Position{.x = x, .y = y, .facing = board::standing(battlefield.zones.find(x, y)->facing)};
            }
        }
    }

    if (best < 0)
    {
        return false;
    }

    unit.position = chosen;
    unit.unplaced = false;

    if (placement.budget.spend(chosen.x, chosen.y, unit.unitType->price))
    {
        clearZone(battlefield.map, scores, battlefield.zones.find(chosen.x, chosen.y)->area);
    }

    if (unit.isAircraft())
    {
        /* Placement overwrites the altitude but retains the flight floor calculated at
           construction. */
        unit.flightFloor = binary::masked(mapCell(battlefield.map, 0, 0)->feature, board::heightMask);
        unit.altitude = groundAltitude;
        placeAircraft(battlefield, unit);
    }

    if (!isHuman(battlefield, unit.side) && (squadSize(*unit.unitType) == board::squadMembers) && !battlefield.map.city)
    {
        const int ground = board::terrainKind(mapCell(battlefield.map, chosen.x, chosen.y)->terrain);
        unit.dugIn = (ground != 2) && (ground != board::buildingTerrain);
    }

    if (placement.rng != nullptr)
    {
        scatterSquadMembers(battlefield, unit, CosmeticRandom{*placement.rng});
    }

    const bool rollsMovement = placement.ready && (placement.rng != nullptr);
    refreshAllowance(unit, 0, rollsMovement ? std::optional{Dice{*placement.rng}} : std::nullopt);

    // The other armies get their orders when the battle starts.
    if (!placement.ready)
    {
        unit.flags &= ~initialOrders;
    }

    unit.flags |= unit_flag::noOrders;

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = board::adjacent(chosen, d);

        if ((tile.x <= 0) || (mapCell(battlefield.map, tile.x, tile.y) == nullptr))
        {
            continue;
        }

        uint8_t * v = &storage::at(scores, cellIndex(battlefield.map, tile.x, tile.y));
        *v = *v > occupancyPenalty ? *v - occupancyPenalty : 0;
    }

    storage::at(scores, cellIndex(battlefield.map, chosen.x, chosen.y)) = 0;
    return true;
}

} // namespace

Position armyEdge(const Battlefield & battlefield, int side)
{
    static const std::array<Position, 4> anchor = {
        {
            {.x = 35, .y = 68, .facing = 0},
            {.x = 1, .y = 35, .facing = 0},
            {.x = 35, .y = 1, .facing = 0},
            {.x = 68, .y = 35, .facing = 0},
        },
    };
    return anchor.at(deploymentFacing(battlefield.scenario, static_cast<int>(defends(battlefield, side))) / 2);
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
                const DetachmentCard & card)
{
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (cards.at(i) == &card)
        {
            pending.at(i) = false;
        }
    }
}

void scorePositions(const Battlefield & battlefield,
                    const Map & map,
                    const Placement & placement,
                    std::span<uint8_t> linesOfSight,
                    const Unit & unit,
                    int radius,
                    int minimum)
{
    for (int x = 0; x < map.width; x++)
    {
        for (int y = 0; y < map.height - (2 * map_limits::rowBias); y++)
        {
            if (placement.allows(x, y, unit.unitType->price) && available(battlefield, unit, x, y))
            {
                storage::at(placement.scores, cellIndex(map, x, y)) =
                    score(battlefield, unit, x, y, radius, minimum, linesOfSight);
            }
        }
    }
}

bool deployMatchingUnits(Battlefield & battlefield,
                         int side,
                         Placement & placement,
                         int & markers,
                         const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                         const DetachmentCard & card,
                         const Unit & unit)
{
    int lastDetachment = -1;

    for (Unit & candidate : battlefield.allUnits())
    {
        if ((candidate.side != side) || (cards.at(candidate.detachment) != &card) || (candidate.unitType != unit.unitType))
        {
            continue;
        }

        if (!placeUnit(battlefield, candidate, placement))
        {
            return false;
        }

        battlefield.placementProgress++;

        if (((battlefield.flags & session_flag::quickBattle) != 0) && (markers != 0) &&
            (lastDetachment != candidate.detachment) &&
            (battlefield.skirmish.objectiveCount < battlefield.skirmish.objectives.size()))
        {
            const auto index = battlefield.skirmish.objectiveCount++;
            battlefield.skirmish.objectives.at(index).front() = candidate.position.x;
            battlefield.skirmish.objectives.at(index).at(1) = candidate.position.y;
            battlefield.objectiveOwner.at(index) = battlefield.armies.at(side).faction - faction_id::imperial;
            markers--;
        }

        lastDetachment = candidate.detachment;
    }

    return true;
}

/* AI armies start on regional positions. These attract allies but must not block
   the tiles until each unit is placed. */
void releaseTiles(Battlefield & battlefield, int side)
{
    for (Unit & unit : battlefield.allUnits())
    {
        unit.unplaced = (unit.side == side) && ((unit.flags & unit_flag::noOrders) == 0U);
    }
}

} // namespace

bool deployForce(Battlefield & battlefield, int side, Random * rng, bool sharedTurn)
{
    battlefield.zones = deploymentZones(battlefield.scenario, static_cast<int>(defends(battlefield, side)));
    battlefield.placementProgress = 0;
    battlefield.formationWidth = 2;
    Map & map = battlefield.map;
    const int size = map.width * map.height;
    storage::Buffer<uint8_t> buffer{2 * static_cast<size_t>(size)};

    if (!buffer)
    {
        return false;
    }

    const auto scores = buffer.view().first(size);
    const auto linesOfSight = buffer.view().last(size);

    /* Only manual deployment paints the zones. Painting it during automatic placement would
       replace saved building flags on the opposing edge. */
    if (isHuman(battlefield, side))
    {
        for (int i = 0; i < size; i++)
        {
            map.cells.at(i).outside = !battlefield.zones.contains(i / map.height, (i % map.height) - map_limits::rowBias);
        }

        markObjects(map);
    }

    const int points = battlefield.armies.at(side).points;
    int markers = (points + halfMarker) / pointsPerMarker;

    if (markers == 0)
    {
        markers = 1;
    }

    const auto & cards = battlefield.armies.at(side).cards;
    /* Ties favor the first detachment. All copies of the same card share a score map for each
       distinct unit type. */
    std::array<bool, map_limits::detachmentSlots> pending{};
    int armyPoints = 0;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        pending.at(i) =
            (cards.at(i) != nullptr) && ((battlefield.armies.at(side).detachmentFlags.at(i) & detachment_flag::parked) == 0U);
        armyPoints += pending.at(i) ? cards.at(i)->price : 0;
    }

    releaseTiles(battlefield, side);
    const unsigned team = teamMask(battlefield, side);
    const int position = std::popcount(team & (binary::bit(side) - 1U));
    const Rect strip = deploymentStrip(battlefield.zones.entries.front().facing, position, std::popcount(team));
    Placement placement{
        .scores = scores,
        .budget = {battlefield.zones, armyPoints},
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

        chooseCard(cards, pending, *card);

        for (const Unit & unit : battlefield.allUnits())
        {
            if ((unit.side != side) || (unit.detachment != detachment) || ((unit.flags & unit_flag::noOrders) != 0U))
            {
                continue;
            }

            int radius{};
            int minimum{};
            weaponBounds(unit, &radius, &minimum);
            memset(scores.data(), 0, scores.size());

            scorePositions(battlefield, map, placement, linesOfSight, unit, radius, minimum);

            if (!deployMatchingUnits(battlefield, side, placement, markers, cards, *card, unit))
            {
                return false;
            }
        }
    }

    return true;
}

bool withinZoneLimits(const Battlefield & battlefield, int side)
{
    std::array<int, DeploymentZones::capacity> points{};
    int total = 0;

    for (const Unit & unit : battlefield.allUnits())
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

        for (size_t i = 0; i < battlefield.zones.count; i++)
        {
            if (battlefield.zones.entries.at(i).contains(unit.position.x, unit.position.y))
            {
                points.at(i) += unit.unitType->price;
            }
        }
    }

    for (size_t i = 0; i < battlefield.zones.count; i++)
    {
        // Shares round down, so 25.9% still meets a limit of 25%.
        if ((total > 0) && (board::percent * points.at(i) / total > battlefield.zones.entries.at(i).percentLimit))
        {
            return false;
        }
    }

    return true;
}

bool canPlace(const Battlefield & battlefield, int x, int y)
{
    const Unit & unit = battlefield.units.at(battlefield.selected);
    const Unit * other = routeBlocker(battlefield, unit, x, y);

    if ((other != nullptr) && battlefield.moveInFormation && sameDetachment(*other, unit))
    {
        return battlefield.zones.contains(x, y);
    }

    return available(battlefield, unit, x, y);
}

namespace
{

void stride(int dir, int * x, int * y)
{
    *x = step_x.at(dir) * (1 + binary::parity(dir));
    *y = step_y.front().at(dir) + ((binary::parity(dir) != 0) ? step_y.at(1).at(dir) : 0);
}

bool largeVehicle(const Unit & unit)
{
    const UnitClass unitClass = unit.unitType->unitClass();
    return (unitClass >= UnitClass::Walker) && (unitClass <= UnitClass::Titan) && unit.unitType->isWide();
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

        unit.formationX = static_cast<int16_t>(x);
        unit.formationY = static_cast<int16_t>(y);
    }
}

bool placeFormation(Battlefield & battlefield, int x, int y, int dir, const Unit & first)
{
    std::array<Position, record_size::unitsPerCard> saved{};
    int n = 0;

    for (; (n < board::unitsPerCard) && (battlefield.selected + n < battlefield.count); n++)
    {
        if ((battlefield.units.at(battlefield.selected + n).side != first.side) ||
            (battlefield.units.at(battlefield.selected + n).detachment != first.detachment))
        {
            break;
        }

        saved.at(n) = battlefield.units.at(battlefield.selected + n).position;
        battlefield.units.at(battlefield.selected + n).position = Position{.x = 0, .y = -3, .facing = 0};
    }

    arrangeFormation(std::span{battlefield.units}.subspan(static_cast<size_t>(battlefield.selected), static_cast<size_t>(n)),
                     dir,
                     battlefield.formationWidth);

    for (int i = 0; i < n; i++)
    {
        Unit & unit = battlefield.units.at(battlefield.selected + i);
        const int tx = x + unit.formationX;
        const int ty = y + unit.formationY;

        if (available(battlefield, unit, tx, ty))
        {
            unit.position = Position{.x = tx, .y = ty, .facing = board::standing(dir)};
        }
    }

    for (int i = 0; i < n; i++)
    {
        if (battlefield.units.at(battlefield.selected + i).position.y >= 0)
        {
            continue;
        }

        for (int j = -1; j < n; j++)
        {
            const Position position = saved.at(j < 0 ? i : j);

            if (available(battlefield, battlefield.units.at(battlefield.selected + i), position.x, position.y))
            {
                battlefield.units.at(battlefield.selected + i).position =
                    Position{.x = position.x, .y = position.y, .facing = board::standing(dir)};
                break;
            }
        }

        if (battlefield.units.at(battlefield.selected + i).position.y < 0)
        {
            for (int j = 0; j < n; j++)
            {
                battlefield.units.at(battlefield.selected + j).position = saved.at(j);
            }

            return false;
        }
    }

    for (int i = 0; i < n; i++)
    {
        placeAircraft(battlefield, battlefield.units.at(battlefield.selected + i));
    }

    return true;
}

} // namespace

/* Vacate the entire detachment before testing offsets. An unavailable cell falls back to
   the unit's old position, then the others' positions. */
bool placeSelected(Battlefield & battlefield, int x, int y, int direction)
{
    Unit & first = battlefield.units.at(battlefield.selected);

    if (!battlefield.zones.contains(x, y))
    {
        return false;
    }

    if (!battlefield.moveInFormation)
    {
        if (!available(battlefield, first, x, y))
        {
            return false;
        }

        first.position = Position{.x = x, .y = y, .facing = board::standing(direction)};
        placeAircraft(battlefield, first);
        return true;
    }

    return placeFormation(battlefield, x, y, direction, first);
}
