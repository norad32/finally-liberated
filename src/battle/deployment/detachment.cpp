#include "fl/battle/ai_army.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <ranges>
#include <span>

namespace
{

constexpr unsigned unitParked = unit_flag::strikeCraft | unit_flag::destroyed;
constexpr int flightClearance = 32;

void positionUnit(const Regiment::Strip * strip,
                  const Battlefield & battlefield,
                  const Position & anchor,
                  int & offset,
                  int first,
                  int j,
                  Unit & unit)
{
    unit.position = (strip != nullptr) ? strip->at(j) : Position{.x = 0, .y = -2, .facing = 1};

    /* A short regional strip still creates the trailing units.
       The unused grid tile retains the detachment's constructor facing. */
    if ((strip != nullptr) && (unit.position.y == -2))
    {
        unit.position.facing = anchor.facing;
    }

    if (battlefield.count != first + 1)
    {
        offset += unit.unitType->isWide() ? 4 : 2;
    }

    unit.formationX = static_cast<int16_t>((strip != nullptr) ? strip->at(j).x - anchor.x : offset);
    unit.formationY = static_cast<int16_t>((strip != nullptr) ? strip->at(j).y - anchor.y : 0);
}

} // namespace

ArmyComposition checkArmy(const Battlefield & battlefield, int armyIndex, std::span<const DetachmentCard * const> cards)
{
    constexpr unsigned relief = 0x4000U;
    const auto detachments =
        cards | std::views::transform(
                    [](const DetachmentCard * card)
                    { return card ? std::span{card->unitTypes}.first(card->count) : std::span<const UnitType * const>{}; });
    int totalCost = 0;
    bool canDeploy = false;

    for (const UnitType * unitType : detachments | std::views::join)
    {
        totalCost += unitType->cost;
        canDeploy = canDeploy || ((unitType->flags & unit_type_flag::strikeCraft) == 0U);
    }

    if (!canDeploy)
    {
        return ArmyComposition::StrikeCraftOnly;
    }

    if ((binary::masked(battlefield.scenario, relief) == 0) || !defends(battlefield, armyIndex))
    {
        return ArmyComposition::Ready;
    }

    // The centre must account for at least 15% of the army's cost, with a 25% limit per unit.
    const int requiredCost = (totalCost * 3) / 20;
    int centreCost = 0;

    for (const UnitType * unitType : detachments | std::views::join)
    {
        if (unitType->cost <= totalCost / 4)
        {
            centreCost += unitType->cost;
            if (centreCost >= requiredCost)
            {
                return ArmyComposition::Ready;
            }
        }
    }

    return ArmyComposition::TooLargeForRelief;
}

void addDetachment(BattleGame & game, int armyIndex, const DetachmentCard & card, int detachment, const Regiment::Strip * strip)
{
    Battlefield & battlefield = game.battlefield;
    battlefield.armies.at(armyIndex).cards.at(detachment) = &card;
    const Position anchor = (strip != nullptr) ? strip->front() : Position{.x = 0, .y = -2, .facing = 0};
    battlefield.armies.at(armyIndex).anchors.at(detachment) = anchor;
    int offset = 0;
    const int first = battlefield.count;
    int detachmentCost = 0;

    for (int j = 0; j < card.count; j++)
    {
        /* The campaign retains the card's nominal order. Only marked unit slots
           allocate units, consume sprite draws and add to the detachment cost. */
        if ((strip == nullptr) && (battlefield.campaignRegimentCount != 0) &&
            ((battlefield.armies.at(armyIndex).roster.live.at(detachment) & regiment_record::unitBit(j)) == 0U))
        {
            continue;
        }

        Unit & unit = battlefield.units.at(battlefield.count++);
        unit.unitType = card.unitTypes.at(j);
        detachmentCost += unit.unitType->cost;
        unit.target = -1;
        unit.detachment = detachment;
        unit.armyIndex = armyIndex;
        positionUnit(strip, battlefield, anchor, offset, first, j, unit);
        unit.flags = sideMask(battlefield, unit.armyIndex);

        if (strip != nullptr)
        {
            armAiUnit(game.catalogue, unit, game.random);
        }

        equipUnit(unit, Dice{game.random});

        /* Retain the strip anchor but construct strike craft on the off-map row, above its
           terrain. */
        if (unit.isFlyer() && ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U))
        {
            battlefield.armies.at(armyIndex).detachmentFlags.at(detachment) |= detachment_flag::parked;
            unit.flags |= unitParked;
            unit.position.x = 0;
            unit.position.y = -2;
            unit.formationX = static_cast<int16_t>(-anchor.x);
            unit.formationY = static_cast<int16_t>(-2 - anchor.y);
            const Tile * tile = mapTile(battlefield.map, 0, -2);
            unit.flightFloor = (tile != nullptr) ? binary::masked(tile->feature, board::heightMask) : 0;
            unit.altitude = unit.flightFloor + flightClearance;

            unit.altitude = std::max(unit.altitude, board::cruiseAltitude);
        }

        if (squadSize(*unit.unitType) > 1)
        {
            unit.flags |= unit_flag::squad;
            makeSquad(unit, CosmeticRandom{game.random});
        }
    }

    /* Count linked units before losses. The detachment total also includes empty unit slots. */
    battlefield.armies.at(armyIndex).baseline.at(detachment) = static_cast<int16_t>((detachmentCost != 0) ? detachmentCost : 1);
    battlefield.armies.at(armyIndex).missingUnits.at(detachment) = card.count - (battlefield.count - first);

    if (strip == nullptr)
    {
        battlefield.armies.at(armyIndex).moraleScore += detachmentCost;
    }
}
