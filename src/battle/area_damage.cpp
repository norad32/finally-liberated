#include "battle/area_damage.hpp"
#include "battle/casualties.hpp"
#include "battle/combat_rules.hpp"
#include "battle/damage.hpp"
#include "battle/geometry.hpp"
#include "battle/roll.hpp"
#include "battle/sound.hpp"
#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>

namespace combat_rules
{

constexpr int cellBytes = 6;
constexpr int collapsePage = 999;
constexpr int collapseStages = 7;
constexpr int blockedTerrain = 5;
constexpr int openTerrain = 6;
constexpr unsigned sideMask = 0xf000000U;
constexpr int holeSuffixBytes = 5;
constexpr int powerScale = 10;
constexpr int damageThreshold = 9;
constexpr int outerRoll = 5;
constexpr int blastLimit = 6;
constexpr int areaScale = 10;

} // namespace combat_rules

namespace
{

struct Column
{
    int top;
    int bottom{};
    int high{1};
};

Column measureColumn(const Structure & structure, int x, int mapHeight)
{
    Column column{.top = mapHeight};
    Reader cells = structure.footprint;

    while (cells.left != 0U)
    {
        const int col = structure.x + static_cast<int16_t>(word(&cells));
        const int y = structure.y + static_cast<int16_t>(word(&cells));
        const int height = static_cast<int16_t>(word(&cells)) / 2;
        word(&cells);

        if (col == x)
        {
            column.top = std::min(column.top, y);
            column.bottom = std::max(column.bottom, y);
            column.high = std::max(column.high, height);
        }
    }

    return column;
}

/* Project one cloud at each roof cell, then fill the front of the column down to ground
   level. Even a gap gets a base cloud. */
void placeClouds(const Session & session, const Structure & structure)
{
    Battle & battle = *session.battle;
    int left = session.map.width;
    int right = -1;
    Reader cells = structure.footprint;

    while (cells.left != 0U)
    {
        const int x = structure.x + static_cast<int16_t>(word(&cells));
        take(&cells, combat_rules::cellBytes);
        left = std::min(x, left);
        right = std::max(x, right);
    }

    left = std::max(left, 0);
    right = std::min(right, session.map.width - 1);

    for (int x = left; x <= right; x++)
    {
        const auto [top, bottom, high] = measureColumn(structure, x, session.map.height);
        const int shift = static_cast<int>((binary::parity(structure.x) == 0) && (binary::parity(x) != 0));
        const int roof = bottom >= top ? bottom - top + 1 : 0;

        for (int i = 0; i < roof + high; i++)
        {
            const int y = bottom + shift - (i < roof ? i : 0);
            const int rise = board::tilePixels * (i < roof ? high : high - 1 - (i - roof));

            if (mapCell(&session.map, x, y) == nullptr)
            {
                continue;
            }

            if (std::cmp_equal(battle.cloud_count, battle.clouds.size()))
            {
                return;
            }

            const combat::Point point = combat::tilePoint(session.map, {.x = x, .y = y, .facing = 0});
            battle.clouds.at(battle.cloud_count++) = Cloud{
                .x = point.x,
                .y = point.y - rise,
                .height = rise,
                .action = static_cast<int>(structure.collapse_action),
            };
        }
    }
}

void crushOccupants(Game & game, const Structure * structure)
{
    if ((structure->collapse_set == combat_rules::collapsePage) && (structure->collapse_action < combat_rules::collapseStages))
    {
        placeClouds(game.session, *structure);
    }

    if ((structure->cost != combat_rules::blockedTerrain) && (structure->cost != combat_rules::openTerrain))
    {
        return;
    }

    Session & session = game.session;
    Reader cells = structure->footprint;

    while (cells.left != 0U)
    {
        const int dx = static_cast<int16_t>(word(&cells));
        const int dy = static_cast<int16_t>(word(&cells));
        take(&cells, 4);
        const int x = structure->x + dx;
        const int y = structure->y + dy + static_cast<int>((binary::parity(structure->x) == 0) && (binary::parity(dx) != 0));

        for (int i = 0; i < session.count; i++)
        {
            Unit * unit = &session.units.at(i);

            if ((occupancyAt(unit, x, y, false, session.owner) & combat_rules::sideMask) == 0U)
            {
                continue;
            }

            /* One casualty call removes the entire squad. Only that
               call, not each individual falling pose, is journaled. */
            if (game.observeAttack != nullptr)
            {
                game.observeAttack("collapse_hits:1", std::to_underlying(unit->id), unit->uses);
            }

            while ((unit->flags & unit_flag::destroyed) == 0U)
            {
                combat::removeMember(game, unit, true);
            }

            break;
        }
    }

    /* Even at zero effects volume, choose and request a sample. Both draws share the runtime
       RNG. */
    drawAt(&game.rng, "collapse:1");
    drawAt(&game.rng, "dispatch_sample:1");
}

} // namespace

void combat::collapse(Game & game, Structure * structure)
{
    crushOccupants(game, structure);
    game.session.battle->terrain_dirty |= damageObject(&game.session.map, structure);
}

namespace
{

/* The center can create or deepen a crater. Neighboring structures still take half power,
   in compass order. */
void damageRing(Game & game, int x, int y, int power, bool center)
{
    Session * session = &game.session;
    Map * map = &session->map;
    const Cell * cell = mapCell(map, x, y);

    if (cell == nullptr)
    {
        return;
    }

    Structure * structure = findStructure(map, x, y);

    if ((structure == nullptr) || (memcmp(&structure->name.at(1), "_HOLE", combat_rules::holeSuffixBytes) == 0))
    {
        if (center && ((structure != nullptr) ||
                       ((board::terrainKind(cell->terrain) == 0) && ((combat::roll(game, "update_crater:1") % 4) == 0))))
        {
            const int index = (structure != nullptr) ? static_cast<int>(structure - map->objects.data()) : map->structures;

            if (updateCrater(map, x, y, structure, map->city ? 'B' : 'A'))
            {
                paintCrater(&game, index);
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

    int score = combat::roll(game, "damage_ring:1") % board::dieSides;
    score +=
        (combat::roll(game, "damage_ring:2") % board::dieSides) + structure->resistance - (power / combat_rules::powerScale);

    if (score < 2)
    {
        combat::collapse(game, structure);
    }
    else if ((score < combat_rules::damageThreshold) && (structure->resistance != 0U))
    {
        structure->resistance--;
    }
}

} // namespace

void pulseDamage(Game * game, const Pulse * pulse)
{
    const Position center = pulse->center;
    const int power = binary::signExtend(pulse->weapon->penetration);
    damageRing(*game, center.x, center.y, power, true);

    for (int i = 0; i < (pulse->radius == 2 ? combat_rules::outerCells : board::directions); i++)
    {
        const Position tile = ringCell(center, binary::parity(center.x), i);
        const bool inner = (pulse->radius == 2) && (i < 8);
        damageRing(*game, tile.x, tile.y, inner ? power : power / 2, inner);
    }
}

namespace
{

void blastUnit(Game & game, Unit * unit, const Projectile & shot)
{
    int members = ((unit->flags & unit_flag::squad) != 0U) ? combat_rules::survivors(unit) : 1;
    combat::Point point;

    while ((combat::roll(game, "area_hit:2") % board::percent <= shot.area * combat_rules::areaScale) && (members-- > 0))
    {
        const auto result = combat::impact(game, nullptr, unit, shot.weapon, point);

        if (result == combat::ImpactResult::Intercepted)
        {
            combat_effects::shieldHit(&game, unit, shot.weapon, true);
            battle_sound::hitShield(game);
        }
        else if (result == combat::ImpactResult::Stopped)
        {
            battle_sound::hitArmour(game);
        }
        else if ((result == combat::ImpactResult::Penetrated) && !combat::absorbDamage(game, unit, 1))
        {
            combat::impactLoss(game, unit, "area_hit:1");
        }
    }
}

} // namespace

void combat::areaHit(Game & game, const Projectile * projectile)
{
    Session & session = game.session;
    Battle & battle = *session.battle;
    const Position center = projectile->cell;

    if (battle.blast_count < combat_rules::blastLimit)
    {
        const Point point = combat::tilePoint(session.map, center);
        battle.blasts.at(battle.blast_count++) = Blast{.x = point.x, .y = point.y};
    }

    for (int i = 0; i < session.count; i++)
    {
        Unit * unit = &session.units.at(i);

        if ((unit->flags & unit_flag::inactive) != 0U)
        {
            continue;
        }

        const int distance = staggeredDistance(center.x, center.y, unit->position.x, unit->position.y) + unit->altitude;

        if ((distance == 0) || ((distance <= 1) && (binary::parity(combat::roll(game, "area_hit:1")) != 0)))
        {
            blastUnit(game, unit, *projectile);
        }
    }

    damageRing(game, center.x, center.y, projectile->weapon->penetration, true);

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = combat::adjacent(center, d);
        damageRing(game, tile.x, tile.y, projectile->weapon->penetration / 2, false);
    }

    battle_sound::blast(game, projectile->weapon);
}

namespace
{

void throwWreck(Fallen & wreck, const Unit & unit, const Push & push)
{
    int height{};
    projectilePosition(&push.motion, push.motion.steps, &wreck.x, &wreck.y, &height);
    wreck.frame =
        board::withHeading(board::wreck, board::heading(wreck.frame + push.heading - board::heading(unit.position.facing)));
}

void resolvePush(Game & game, Unit * unit, const Push & push, int rolls, bool crushed)
{
    const Battle & battle = *game.session.battle;

    while ((rolls--) != 0)
    {
        combat::Point point;
        const auto hit = crushed ? combat::ImpactResult::Penetrated : combat::impact(game, nullptr, unit, push.weapon, point);

        if (hit == combat::ImpactResult::Intercepted)
        {
            combat_effects::shieldHit(&game, unit, push.weapon, true);
        }
        else if ((hit == combat::ImpactResult::Penetrated) && (crushed || !combat::absorbDamage(game, unit, 1)))
        {
            const int before = battle.fallen_count;
            combat::impactLoss(game, unit, crushed ? "land_push:1" : "land_push:2");

            if (((unit->flags & unit_flag::squad) == 0U) && (battle.fallen_count > before))
            {
                throwWreck(game.session.battle->fallen.at(before), *unit, push);
            }

            return;
        }
    }
}

} // namespace

/* Use the two rolls saved at displacement, but resolve armour on landing. A final pulse
   destroys ordinary units outright. */
void landPush(Game * game, Unit * unit, const Push * push)
{
    const bool final = push->state == 5;
    const bool outer = final && (push->distance >= 3);
    const bool titan = final && !outer && ((unit->flags & unit_flag::titan) != 0U);
    constexpr int titanRolls = 6;
    int rolls = titan ? titanRolls : push->state + 1;

    if (outer)
    {
        rolls = static_cast<int>(push->hit % combat_rules::outerRoll > 1);
    }

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        scatterSquadMembers(unit, &game->rng);

        if (!final && (binary::parity(push->impactRoll) == 0))
        {
            rolls = 0;
        }
        else if (!outer && (!final || ((unit->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry)))
        {
            combat::thinSquad(*game, unit, true);
            combat::casualty(*game, unit, "land_push:3");
            return;
        }
    }

    resolvePush(*game, unit, *push, rolls, final && !outer && !titan);
}
