#include "battle/combat/area_damage.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/map/map.hpp"
#include "battle/movement/occupancy.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/footprint.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <cstring>
#include <utility>

namespace
{

constexpr unsigned sideMask = 0xf000000U;
constexpr int holeSuffixBytes = 5;
constexpr int powerScale = 10;
constexpr int damageThreshold = 9;
constexpr int areaScale = 10;

} // namespace

namespace
{

void crushOccupants(BattleGame & game, const Structure * structure)
{
    game.events(battle_event::StructureCollapsed{.structure = structure});

    if ((structure->cost != board::blockedTerrain) && (structure->cost != board::buildingTerrain))
    {
        return;
    }

    MatchState & session = game.session;
    Reader cells = structure->footprint;

    while (cells.left != 0U)
    {
        const FootprintTile tile = nextFootprintTile(*structure, cells);

        for (int i = 0; i < session.count; i++)
        {
            Unit * unit = &session.units.at(i);

            if ((occupancyAt(unit, tile.x, tile.y, false, session.owner) & sideMask) == 0U)
            {
                continue;
            }

            /* One casualty call removes the entire squad. Only that
               call, not each individual falling pose, is journaled. */
            game.events(battle_event::ActionTraced{.site = "collapse_hits:1", .unitIndex = i});

            combat::removeAllMembers(game, unit, true);

            break;
        }
    }

    game.events(battle_event::OccupantsCrushed{});
}

} // namespace

void combat::collapse(BattleGame & game, Structure * structure)
{
    crushOccupants(game, structure);

    if (damageObject(&game.session.map, structure))
    {
        game.events(battle_event::TerrainChanged{});
    }
}

namespace
{

/* The center can create or deepen a crater. Neighboring structures still take half power,
   in compass order. */
void damageRing(BattleGame & game, int x, int y, int power, bool center)
{
    MatchState * session = &game.session;
    Map * map = &session->map;
    const Cell * cell = mapCell(map, x, y);

    if (cell == nullptr)
    {
        return;
    }

    Structure * structure = findStructure(map, x, y);

    if ((structure == nullptr) || (memcmp(&structure->name.at(1), "_HOLE", holeSuffixBytes) == 0))
    {
        if (center && ((structure != nullptr) ||
                       ((board::terrainKind(cell->terrain) == 0) && ((Dice{game.rng}.roll("update_crater:1") % 4) == 0))))
        {
            const int index = (structure != nullptr) ? static_cast<int>(structure - map->objects.data()) : map->structures;

            if (updateCrater(map, x, y, structure, map->city ? 'B' : 'A'))
            {
                game.events(battle_event::CraterChanged{.structureIndex = index});
            }
        }

        return;
    }

    if (structure->damage == 0U)
    {
        structure = findDamageable(map, x, y);
    }

    if (structure == nullptr)
    {
        return;
    }

    int score = Dice{game.rng}.roll("damage_ring:1") % board::dieSides;
    score += (Dice{game.rng}.roll("damage_ring:2") % board::dieSides) + structure->resistance - (power / powerScale);

    if (score < 2)
    {
        combat::collapse(game, structure);
    }
    else if ((score < damageThreshold) && (structure->resistance != 0U))
    {
        structure->resistance--;
    }
}

} // namespace

namespace
{

void blastUnit(BattleGame & game, Unit * unit, const Projectile & shot)
{
    int members = ((unit->flags & unit_flag::squad) != 0U) ? combat_rules::survivors(unit) : 1;
    combat::Point point;

    while ((Dice{game.rng}.roll("area_hit:2") % board::percent <= shot.area * areaScale) && (members-- > 0))
    {
        const auto result = combat::impact(game, nullptr, unit, shot.weapon, point);

        if (result == combat::ImpactResult::Intercepted)
        {
            combat_effects::shieldHit(&game, unit, shot.weapon, true);
            game.events(battle_event::ShieldHit{.unitIndex = game.session.unitIndex(unit)});
        }
        else if (result == combat::ImpactResult::Stopped)
        {
            game.events(battle_event::ArmourHit{.unitIndex = game.session.unitIndex(unit)});
        }
        else if ((result == combat::ImpactResult::Penetrated) && !combat::absorbDamage(game, unit, 1))
        {
            combat::impactLoss(game, unit, "area_hit:1");
        }
    }
}

void flash(MatchState & session, Position center)
{
    Battle & battle = *session.battle;

    if (std::cmp_less(battle.blast_count, battle.blasts.size()))
    {
        const combat::Point point = combat::tilePoint(session.map, center);
        battle.blasts.at(battle.blast_count++) = Blast{.x = point.x, .y = point.y};
    }
}

} // namespace

void combat::damageGround(BattleGame & game, Position center, int power, int radius)
{
    damageRing(game, center.x, center.y, power, true);

    for (int i = 0; i < (radius == 2 ? combat_rules::outerCells : board::directions); i++)
    {
        const Position tile = ringCell(center, binary::parity(center.x), i);
        const bool inner = (radius == 2) && (i < 8);
        damageRing(game, tile.x, tile.y, inner ? power : power / 2, inner);
    }
}

void combat::areaHit(BattleGame & game, const Projectile * projectile)
{
    MatchState & session = game.session;
    const Position center = projectile->cell;
    const bool large = projectile->weapon->key == weapon_key::explosiveGutbuster;
    const int radius = large ? 2 : 1;
    flash(session, center);

    for (int d = 1; large && (d < board::directions); d += 2)
    {
        const Position tile = board::adjacent(center, d);

        if (mapCell(&session.map, tile.x, tile.y) != nullptr)
        {
            flash(session, tile);
        }
    }

    for (int i = 0; i < session.count; i++)
    {
        Unit * unit = &session.units.at(i);

        if ((unit->flags & unit_flag::inactive) != 0U)
        {
            continue;
        }

        const int distance = staggeredDistance(center.x, center.y, unit->position.x, unit->position.y) + unit->altitude;

        if ((distance < radius) || ((distance == radius) && (binary::parity(Dice{game.rng}.roll("area_hit:1")) != 0)))
        {
            blastUnit(game, unit, *projectile);
        }
    }

    damageGround(game, center, projectile->weapon->penetration, radius);
    game.events(battle_event::BlastLanded{.weapon = projectile->weapon});
}
