#include "battle/combat/area_damage.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/losses.hpp"
#include "battle/map/footprints.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <utility>

namespace
{

constexpr unsigned armyMask = 0xf000000U;
constexpr int powerScale = 10;
constexpr int damageThreshold = 9;
constexpr int areaScale = 10;

void crushOccupants(BattleGame & game, const Building * building)
{
    game.events(battle_event::BuildingCollapsed{.building = building});

    if ((building->cost != board::impassableTerrain) && (building->cost != board::buildingTerrain))
    {
        return;
    }

    Battlefield & battlefield = game.battlefield;
    Reader tiles = building->footprint;

    while (tiles.left != 0U)
    {
        const FootprintTile tile = nextFootprintTile(*building, tiles);

        for (int i = 0; i < battlefield.count; i++)
        {
            Unit & unit = battlefield.units.at(i);

            if ((occupancyAt(unit, tile.x, tile.y, false, battlefield.viewer) & armyMask) == 0U)
            {
                continue;
            }

            /* The loss of the entire squad is recorded as one action. */
            game.events(battle_event::ActionTraced{.site = "collapse_hits:1", .unitIndex = i});

            combat::removeAllSquadMembers(game, unit, true);

            break;
        }
    }

    game.events(battle_event::OccupantsCrushed{});
}

} // namespace

void combat::collapse(BattleGame & game, Building * building)
{
    crushOccupants(game, building);

    if (damageObject(game.battlefield.map, building))
    {
        game.events(battle_event::TerrainChanged{});
    }
}

namespace
{

/* The centre can create or deepen a crater. Neighbouring buildings still take half power,
   in facing dial order. */
void damageRing(BattleGame & game, int x, int y, int power, bool centre)
{
    Battlefield & battlefield = game.battlefield;
    Map & map = battlefield.map;
    const Tile * tile = mapTile(map, x, y);

    if (tile == nullptr)
    {
        return;
    }

    Building * building = findBuilding(map, x, y);

    if ((building == nullptr) || isCrater(*building))
    {
        if (centre && ((building != nullptr) || ((board::terrainKind(tile->terrain) == board::openTerrain) &&
                                                 ((Dice{game.random}.roll("update_crater:1") % 4) == 0))))
        {
            const int index = (building != nullptr) ? static_cast<int>(building - map.objects.data()) : map.buildings;

            if (updateCrater(map, x, y, building, map.city ? 'B' : 'A'))
            {
                game.events(battle_event::CraterChanged{.buildingIndex = index});
            }
        }

        return;
    }

    if (building->damage == 0U)
    {
        building = findDamageable(map, x, y);
    }

    if (building == nullptr)
    {
        return;
    }

    int score = Dice{game.random}.roll("damage_ring:1") % board::dieSides;
    score += (Dice{game.random}.roll("damage_ring:2") % board::dieSides) + building->resistance - (power / powerScale);

    if (score < 2)
    {
        combat::collapse(game, building);
    }
    else if ((score < damageThreshold) && (building->resistance != 0U))
    {
        building->resistance--;
    }
}

void blastUnit(BattleGame & game, Unit & unit, const Projectile & shot)
{
    int squadMembers = unit.isSquad() ? combat::survivors(unit) : 1;

    while ((Dice{game.random}.roll("area_hit:2") % board::percent <= shot.area * areaScale) && (squadMembers-- > 0))
    {
        const auto result = combat::impact(game, nullptr, unit, *shot.weapon).result;

        if (result == combat::ImpactResult::Intercepted)
        {
            combat::shieldHit(game, unit, *shot.weapon, true);
            game.events(battle_event::ShieldHit{.unitIndex = game.battlefield.unitIndex(unit)});
        }
        else if (result == combat::ImpactResult::Stopped)
        {
            game.events(battle_event::ArmourHit{.unitIndex = game.battlefield.unitIndex(unit)});
        }
        else if ((result == combat::ImpactResult::Penetrated) && !combat::absorbDamage(game, unit, 1))
        {
            combat::impactLoss(game, unit, "area_hit:1");
        }
    }
}

void flash(Battlefield & battlefield, Position centre)
{
    Battle & battle = *battlefield.battle;

    if (std::cmp_less(battle.blastCount, battle.blasts.size()))
    {
        const Pixel point = combat::tilePoint(battlefield.map, centre);
        battle.blasts.at(battle.blastCount++) = Blast{.x = point.x, .y = point.y};
    }
}

} // namespace

void combat::damageGround(BattleGame & game, Position centre, int power, int radius)
{
    damageRing(game, centre.x, centre.y, power, true);

    for (int i = 0; i < (radius == 2 ? combat::outerTiles : board::directions); i++)
    {
        const Position tile = ringTile(centre, binary::parity(centre.x), i);
        const bool inner = (radius == 2) && (i < 8);
        damageRing(game, tile.x, tile.y, inner ? power : power / 2, inner);
    }
}

void combat::areaHit(BattleGame & game, const Projectile & projectile)
{
    Battlefield & battlefield = game.battlefield;
    const Position centre = projectile.tile;
    const bool large = projectile.weapon->key == weapon_key::gutbusterExplosion;
    const int radius = large ? 2 : 1;
    flash(battlefield, centre);

    for (int d = 1; large && (d < board::directions); d += 2)
    {
        const Position tile = board::adjacent(centre, d);

        if (mapTile(battlefield.map, tile.x, tile.y) != nullptr)
        {
            flash(battlefield, tile);
        }
    }

    for (Unit & unit : battlefield.allUnits())
    {
        if (!unit.isActive())
        {
            continue;
        }

        const int distance = staggeredDistance(centre, unit.position) + unit.altitude;

        if ((distance < radius) || ((distance == radius) && (binary::parity(Dice{game.random}.roll("area_hit:1")) != 0)))
        {
            blastUnit(game, unit, projectile);
        }
    }

    damageGround(game, centre, projectile.weapon->penetration, radius);
    game.events(battle_event::BlastLanded{.weapon = projectile.weapon});
}
