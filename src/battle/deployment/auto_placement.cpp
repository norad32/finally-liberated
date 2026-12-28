#include "battle/ai/tile_score.hpp"
#include "battle/deployment/placement.hpp"
#include "battle/map/footprints.hpp"
#include "battle/map/sight.hpp"
#include "fl/battle/allowance.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/buffer.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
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
#include <span>

namespace
{

constexpr int centreWeight = 21;
constexpr int minimumWeight = 12;
constexpr int groundAltitude = 48;
constexpr int occupancyPenalty = 30;
constexpr int halfMarker = 1000;
constexpr int moralePerMarker = 2000;

class DeploymentAreaLimit
{
public:
    DeploymentAreaLimit(const DeploymentAreas & deploymentAreas, int armyCost) : deploymentAreas_{deploymentAreas}
    {
        for (size_t i = 0; i < deploymentAreas_.count; i++)
        {
            remaining_.at(i) = deploymentAreas_.entries.at(i).percentLimit * armyCost / board::percent;
        }
    }

    [[nodiscard]] bool affords(int x, int y, int cost) const
    {
        for (size_t i = 0; i < deploymentAreas_.count; i++)
        {
            if (deploymentAreas_.entries.at(i).contains(x, y) && affords(i, cost))
            {
                return true;
            }
        }

        return false;
    }

    [[nodiscard]] bool spend(int x, int y, int cost)
    {
        for (size_t i = 0; i < deploymentAreas_.count; i++)
        {
            if (deploymentAreas_.entries.at(i).contains(x, y))
            {
                remaining_.at(i) -= cost;
                return !affords(i, cost);
            }
        }

        return false;
    }

private:
    [[nodiscard]] bool affords(size_t areaIndex, int cost) const
    {
        return (deploymentAreas_.entries.at(areaIndex).percentLimit == DeploymentArea::unlimited) ||
               (cost <= remaining_.at(areaIndex));
    }

    DeploymentAreas deploymentAreas_;
    std::array<int, DeploymentAreas::capacity> remaining_{};
};

struct Placement
{
    std::span<uint8_t> scores;
    DeploymentAreaLimit areaLimit;
    Rect strip;
    Random * random;
    bool ready;

    [[nodiscard]] bool allows(int x, int y, int cost) const
    {
        return (x >= strip.x) && (y >= strip.y) && (x < strip.x + strip.w) && (y < strip.y + strip.h) &&
               areaLimit.affords(x, y, cost);
    }
};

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
    const int armyIndex = sample.armyIndex;
    int value = centreWeight -
                abs(((binary::masked(battlefield.deploymentAreas.entries.front().facing, 2U) != 0) ? x : y) - board::wildcard);
    const Position position{.x = x, .y = y};
    const bool quickBattle = (battlefield.flags & session_flag::quickBattle) != 0;
    value =
        (value < 0 ? 0 : value * tile_score::inwardWeight) + terrainScore(*mapTile(battlefield.map, x, y)) +
        spacingScore(battlefield, sample, position, 0) +
        objectiveScore(battlefield, armyIndex, position, quickBattle ? OwnObjectives::CountLess : OwnObjectives::CountFully);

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
            value += threatInLineOfSight(battlefield, armyIndex, linesOfSight.data());
        }
    }

    return std::clamp(value / 2, 0, UINT8_MAX);
}

void clearDeploymentArea(const Map & map, std::span<uint8_t> scores, const Rect & area)
{
    for (int x = area.x; x < area.x + area.w; x++)
    {
        for (int y = area.y; y < area.y + area.h; y++)
        {
            storage::at(scores, tileIndex(map, x, y)) = 0;
        }
    }
}

/* A tile scores zero if it is poor or its deployment area is full. The original then took the first free
   tile on the map, even outside the deployment areas. Fall back to the army's own edge first. */
int placementRank(const Battlefield & battlefield, int placementScore, int x, int y)
{
    if (placementScore > 0)
    {
        return placementScore + 1;
    }

    return static_cast<int>(battlefield.deploymentAreas.entries.front().contains(x, y));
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
            const int rank = placementRank(battlefield, storage::at(scores, tileIndex(battlefield.map, x, y)), x, y);

            if ((rank > best) && canDeployAt(battlefield, unit, x, y))
            {
                best = rank;
                chosen = Position{.x = x, .y = y, .facing = board::standing(battlefield.deploymentAreas.find(x, y)->facing)};
            }
        }
    }

    if (best < 0)
    {
        return false;
    }

    unit.position = chosen;
    unit.unplaced = false;

    if (placement.areaLimit.spend(chosen.x, chosen.y, unit.unitType->cost))
    {
        clearDeploymentArea(battlefield.map, scores, battlefield.deploymentAreas.find(chosen.x, chosen.y)->area);
    }

    if (unit.isFlyer())
    {
        /* Placement overwrites the altitude but retains the flight floor calculated at
           construction. */
        unit.flightFloor = binary::masked(mapTile(battlefield.map, 0, 0)->feature, board::heightMask);
        unit.altitude = groundAltitude;
        placeFlyer(battlefield, unit);
    }

    if (!isHuman(battlefield, unit.armyIndex) && (squadSize(*unit.unitType) == board::squadMembers) && !battlefield.map.city)
    {
        const int ground = board::terrainKind(mapTile(battlefield.map, chosen.x, chosen.y)->terrain);
        unit.entrenched = (ground != 2) && (ground != board::buildingTerrain);
    }

    if (placement.random != nullptr)
    {
        positionSquadMembers(unit, CosmeticRandom{*placement.random});
    }

    const bool rollsMovement = placement.ready && (placement.random != nullptr);
    refreshAllowance(unit, 0, rollsMovement ? std::optional{Dice{*placement.random}} : std::nullopt);

    if (!placement.ready)
    {
        unit.flags &= ~initialOrders;
    }

    unit.flags |= unit_flag::done;

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = board::adjacent(chosen, d);

        if ((tile.x <= 0) || (mapTile(battlefield.map, tile.x, tile.y) == nullptr))
        {
            continue;
        }

        uint8_t * v = &storage::at(scores, tileIndex(battlefield.map, tile.x, tile.y));
        *v = *v > occupancyPenalty ? *v - occupancyPenalty : 0;
    }

    storage::at(scores, tileIndex(battlefield.map, chosen.x, chosen.y)) = 0;
    return true;
}

int chooseDetachment(const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                     const std::array<bool, map_limits::detachmentSlots> & pending)
{
    int detachment = -1;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if (pending.at(i) && ((detachment < 0) || (cards.at(i)->cost < cards.at(detachment)->cost)))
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
            if (placement.allows(x, y, unit.unitType->cost) && canDeployAt(battlefield, unit, x, y))
            {
                storage::at(placement.scores, tileIndex(map, x, y)) =
                    score(battlefield, unit, x, y, radius, minimum, linesOfSight);
            }
        }
    }
}

bool deployMatchingUnits(Battlefield & battlefield,
                         int armyIndex,
                         Placement & placement,
                         int & markers,
                         const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                         const DetachmentCard & card,
                         const Unit & unit)
{
    int lastDetachment = -1;

    for (Unit & candidate : battlefield.allUnits())
    {
        if ((candidate.armyIndex != armyIndex) || (cards.at(candidate.detachment) != &card) ||
            (candidate.unitType != unit.unitType))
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
            (battlefield.quickBattleRegion.objectiveCount < battlefield.quickBattleRegion.objectives.size()))
        {
            const auto index = battlefield.quickBattleRegion.objectiveCount++;
            battlefield.quickBattleRegion.objectives.at(index).front() = candidate.position.x;
            battlefield.quickBattleRegion.objectives.at(index).at(1) = candidate.position.y;
            battlefield.objectiveOwner.at(index) = battlefield.armies.at(armyIndex).armyType - army_type::imperial;
            markers--;
        }

        lastDetachment = candidate.detachment;
    }

    return true;
}

/* Computer armies start on regional positions. These attract allies but must not block
   the tiles until each unit is placed. */
void releaseTiles(Battlefield & battlefield, int armyIndex)
{
    for (Unit & unit : battlefield.allUnits())
    {
        unit.unplaced = (unit.armyIndex == armyIndex) && ((unit.flags & unit_flag::done) == 0U);
    }
}

} // namespace

bool deployArmy(Battlefield & battlefield, int armyIndex, Random * random, bool playMode)
{
    battlefield.deploymentAreas = deploymentAreas(battlefield.scenario, static_cast<int>(defends(battlefield, armyIndex)));
    battlefield.placementProgress = 0;
    battlefield.lineFormation = 2;
    Map & map = battlefield.map;
    const int size = map.width * map.height;
    storage::Buffer<uint8_t> buffer{2 * static_cast<size_t>(size)};

    if (!buffer)
    {
        return false;
    }

    const auto scores = buffer.view().first(size);
    const auto linesOfSight = buffer.view().last(size);

    /* Only manual deployment paints the deployment areas. Painting them during automatic placement would
       replace saved building flags on the opposing edge. */
    if (isHuman(battlefield, armyIndex))
    {
        for (int i = 0; i < size; i++)
        {
            map.tiles.at(i).outside =
                !battlefield.deploymentAreas.contains(i / map.height, (i % map.height) - map_limits::rowBias);
        }

        markObjects(map);
    }

    const int moraleScore = battlefield.armies.at(armyIndex).moraleScore;
    int markers = (moraleScore + halfMarker) / moralePerMarker;

    if (markers == 0)
    {
        markers = 1;
    }

    const auto & cards = battlefield.armies.at(armyIndex).cards;
    /* Ties favour the first detachment. All copies of the same card share a score map for each
       distinct unit type. */
    std::array<bool, map_limits::detachmentSlots> pending{};
    int armyCost = 0;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        pending.at(i) = (cards.at(i) != nullptr) &&
                        ((battlefield.armies.at(armyIndex).detachmentFlags.at(i) & detachment_flag::parked) == 0U);
        armyCost += pending.at(i) ? cards.at(i)->cost : 0;
    }

    releaseTiles(battlefield, armyIndex);
    const unsigned side = sideMask(battlefield, armyIndex);
    const int position = std::popcount(side & (binary::bit(armyIndex) - 1U));
    const Rect strip = deploymentStrip(battlefield.deploymentAreas.entries.front().facing, position, std::popcount(side));
    Placement placement{
        .scores = scores,
        .areaLimit = {battlefield.deploymentAreas, armyCost},
        .strip = strip,
        .random = random,
        .ready = playMode || (armyIndex == 0),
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
            if ((unit.armyIndex != armyIndex) || (unit.detachment != detachment) || ((unit.flags & unit_flag::done) != 0U))
            {
                continue;
            }

            int radius{};
            int minimum{};
            weaponBounds(unit, &radius, &minimum);
            memset(scores.data(), 0, scores.size());

            scorePositions(battlefield, map, placement, linesOfSight, unit, radius, minimum);

            if (!deployMatchingUnits(battlefield, armyIndex, placement, markers, cards, *card, unit))
            {
                return false;
            }
        }
    }

    return true;
}
