#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/travel_cost.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/pulse_field.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>

namespace
{

constexpr int minimumRange = 12;
constexpr int rangeDivisor = 7;
constexpr int edgeLimit = 67;
constexpr int longPauseMs = 850;
constexpr int shortPauseMs = 300;
constexpr int pixelsPerStep = 15;
constexpr int vehicleHeight = 8;
constexpr int pulseRows = 32;
constexpr int pulseColumns = 16;
constexpr int outerRoll = 5;

void tracePulse(Dice dice, Projectile * projectile, const Map * map, Position & end, int range, int & direction)
{
    int distance = minimumRange;

    for (int i = 0; i < 2 * (range - minimumRange) / rangeDivisor; i++)
    {
        distance += (dice.roll("launch_special:1") % board::dieSides) + 1;
    }

    if (distance < range)
    {
        direction = board::opposite(direction);
    }

    for (int i = abs(range - distance); i != 0; i--)
    {
        const int y = end.y + step_y.at(binary::parity(end.x)).at(direction);

        if ((y < -1) || (y > map->height - pulse_field::bottomMargin))
        {
            break;
        }

        end.y = y;
        const int x = end.x + step_x.at(direction);

        if ((x < 0) || (x >= map->width))
        {
            break;
        }

        end.x = x;
    }

    if (((dice.roll("launch_special:5") % 3) != 0) || pulse_field::inField(map, end))
    {
        dice.roll("launch_special:6");
        dice.roll("launch_special:7");
        int d = binary::masked(dice.roll("launch_special:8"), board::directionMask);

        for (int n = map->width + map->height; (n != 0) && pulse_field::inField(map, end); n--)
        {
            if (end.y < 2)
            {
                d = 4;
            }
            else if (end.y > edgeLimit)
            {
                d = 0;
            }

            if (end.x < 2)
            {
                d = 2;
            }
            else if (end.x > edgeLimit)
            {
                d = board::west;
            }

            end = board::adjacent(end, d);
        }
    }

    if (end.x < 0)
    {
        end.x = 0, projectile->clipped = true;
    }

    if (end.x >= map->width)
    {
        end.x = map->width - 1, projectile->clipped = true;
    }

    if (end.y < -1)
    {
        end.y = -1, projectile->clipped = true;
    }
}

/* Use the blast column's parity even after the moving unit crosses into a different
   column. */
void displace(MatchState * session, Dice dice, const Pulse * p, int index, int distance, int reach)
{
    static constexpr std::array<int, 24> dx = {
        {0, -1, 1, 1, 0, 2, 2, 1, 1, 1, 2, 0, 0, 1, -1, -1, -1, -2, -2, -1, -1, -1, -2, 0},
    };
    static constexpr std::array<std::array<int, 24>, 2> dy = {
        {
            {-1, 0, 0, 0, -1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, -1},
            {-1, -1, -1, -1, -1, 0, 0, -1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, -1, 0, -1, 0, -1},
        },
    };
    const Map * map = &session->map;
    Unit * unit = &session->units.at(index);
    const Position position = p->center;
    const Position start = unit->position;
    const int d = (start.x == position.x) && (start.y == position.y)
                      ? dice.roll("impact_event:2") % 8
                      : tileDirection(position.x, position.y, start.x, start.y, 0);
    const int variant = (d * 3) + (dice.roll("impact_event:3") % 3);
    bool fixed = (unit->flags & unit_flag::titan) != 0U;

    while (!fixed && (staggeredDistance(position.x, position.y, unit->position.x, unit->position.y) <= reach))
    {
        int x = unit->position.x + dx.at(variant);
        int y = unit->position.y + dy.at(binary::parity(position.x)).at(variant);

        x = std::max(x, 0);

        if (x >= map->width)
        {
            x = map->width - 1;
        }

        y = std::max(y, -map_limits::rowBias);

        if (y >= map->height - map_limits::rowBias)
        {
            y = map->height - map_limits::rowBias - 1;
        }

        if (((x == unit->position.x) && (y == unit->position.y)) || !canLand(session, unit, x, y, d))
        {
            fixed = true;
            break;
        }

        unit->position.x = x;
        unit->position.y = y;
    }

    unit->route.goal = unit->position;
    Push * push = &session->battle->pushes.at(index);

    if (push->weapon == nullptr)
    {
        session->battle->push_count++;
    }

    *push = Push{
        .weapon = p->weapon,
        .state = p->state,
        .distance = distance,
        .pause = (p->state == 0) || (p->state == pulsa::finalState) ? longPauseMs : shortPauseMs,
    };
    Projectile * motion = &push->motion;
    motion->cell = start;
    motion->x = start.x * board::tilePixels;
    motion->y = screenY(map, start);
    motion->dx = (unit->position.x * board::tilePixels) + static_cast<int>(fixed) - motion->x;
    motion->dy = screenY(map, unit->position) + static_cast<int>(fixed) - motion->y;
    motion->steps = (abs(motion->dx) > abs(motion->dy) ? abs(motion->dx) : abs(motion->dy)) / pixelsPerStep;
    motion->pulsa = true;
    motion->height = ((unit->flags & unit_flag::squad) != 0U) ? 0 : vehicleHeight;
    push->hit = dice.roll("impact_event:4");
    push->impactRoll = dice.roll("impact_event:5");
    push->heading = board::heading(unitFrame(unit));

    if ((unit->flags & unit_flag::titan) == 0U)
    {
        push->heading = binary::masked((push->heading + ((binary::parity(dice.roll("impact_event:6")) != 0) ? 1 : -1)),
                                       board::directionMask);
    }

    motion->angle = ((unit->flags & unit_flag::squad) != 0U) ? board::heading(unitFrame(unit)) : push->heading;
}

void throwWreck(Fallen & wreck, const Unit & unit, const Push & push)
{
    int height{};
    projectilePosition(&push.motion, push.motion.steps, &wreck.x, &wreck.y, &height);
    wreck.frame =
        board::withHeading(board::wreck, board::heading(wreck.frame + push.heading - board::heading(unit.position.facing)));
}

void resolvePush(BattleGame & game, Unit * unit, const Push & push, int rolls, bool crushed)
{
    const Battle & battle = *game.session.battle;

    while ((rolls--) != 0)
    {
        combat::Point point;
        const auto hit = crushed ? combat::ImpactResult::Penetrated : combat::impact(game, nullptr, unit, push.weapon, point);

        if (hit == combat::ImpactResult::Intercepted)
        {
            game.events(battle_event::ShieldHit{.unitIndex = game.session.unitIndex(unit)});
            combat_effects::shieldHit(&game, unit, push.weapon, true);
        }
        else if ((hit == combat::ImpactResult::Penetrated) && !crushed && combat::absorbDamage(game, unit, 1))
        {
            game.events(battle_event::ArmourHit{.unitIndex = game.session.unitIndex(unit)});
        }
        else if (hit == combat::ImpactResult::Penetrated)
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

/* Roll distance first, then scatter. The Pulsa shift by four always clears the scatter
   length, but all three draws still occur. */
void launchPulsa(BattleGame * game, Unit * unit, Projectile * projectile)
{
    const Map * map = &game->session.map;
    const Position from = unit->position;
    Position end = projectile->cell;
    const int range = staggeredDistance(from.x, from.y, end.x, end.y);

    if (range < minimumRange)
    {
        unit->uses = binary::masked((unit->uses + weapon_bank::cost(2)), weapon_bank::all);
        return;
    }

    int direction = tileDirection(from.x, from.y, end.x, end.y, 0);
    tracePulse(Dice{game->rng}, projectile, map, end, range, direction);

    if (end.y > map->height - pulse_field::bottomMargin)
    {
        end.y = map->height - pulse_field::bottomMargin, projectile->clipped = true;
    }

    projectile->cell = end;
    projectile->angle = tileDirection(from.x, from.y, end.x, end.y, direction);
    projectile->x = from.x * board::tilePixels;
    projectile->y = screenY(map, from);
    projectile->dx = (end.x * board::tilePixels) - projectile->x;

    if (projectile->dx == 0)
    {
        projectile->dx++;
    }

    projectile->dy = screenY(map, end) - projectile->y;
    projectile->pulsa = true;
    projectile->height = pulse_field::launchHeight;
    projectile->delay = pulse_field::delayMs;
}

// Returns false if the target is too close.
bool weapon_effects::launchPulsaRokkit(BattleGame & game, Unit & unit, Projectile & shot)
{
    launchPulsa(&game, &unit, &shot);

    if (!shot.pulsa)
    {
        return false;
    }

    const MatchState & session = game.session;
    Battle & battle = *session.battle;
    const combat::Point from{.x = shot.x, .y = shot.y};
    combat::Point to{.x = shot.x + shot.dx, .y = shot.y + shot.dy};
    const int span = combat::longestSide(from, to);

    if (shot.clipped)
    {
        to = combat::extendRay(session.map, from, to);
    }

    flight::fly(*session.battle, &shot, shot.angle, to.x, to.y, span);
    shot.steps = (combat::longestSide(from, to) / Projectile::pulseStep) + 1;
    battle.phase.followToTile(battle.timing.missiles.at(shot.sheet).flight.at(shot.angle).ms.front() *
                              ((span / Projectile::pulseStep) + 1) / 2);
    battle.area_focus = shot.cell;
    return true;
}

void startPulse(BattleGame * game, const Projectile * shot)
{
    Battle * battle = game->session.battle.get();
    battle->phase.pause(pulse_field::startDelayMs);

    if (shot->clipped || (battle->pulse_count == pulseRows * pulseColumns))
    {
        return;
    }

    const int d = shot->angle;
    Pulse * p = &battle->pulses.at(battle->pulse_count++);
    *p = Pulse{
        .weapon = shot->weapon,
        .center = shot->cell,
        .owner = game->session.turn,
        .state = Dice{game->rng}.roll("pulsa_launch:1") % board::dieSides,
        .radius = 1,
        .direction = d,
        .action = (binary::masked(d, 3U) == 0) ? 3 : 1 + static_cast<int>(d >= 4),
    };
    p->snapshot.terrain.fill(board::fieldTerrain);
    p->snapshot.height.fill(board::fieldTerrain);
}

void markPulseNeighbors(Map * map, Position center)
{
    for (int d = 0; d < board::directions; d += 2)
    {
        pulse_field::markField(map, ringCell(center, binary::parity(center.x), d));
    }
}

void pulsa::detonate(BattleGame * game, Pulse * p)
{
    MatchState * session = &game->session;
    const int reach = p->radius + static_cast<int>(p->state == 5);
    const Position position = p->center;
    pulse_field::snapshot(&session->map, p->center, p->snapshot, true);
    pulse_field::snapshot(&session->map, p->center, p->snapshot, false);

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        if ((unit->flags & unit_flag::inactive) != 0U)
        {
            continue;
        }

        const int distance = staggeredDistance(position.x, position.y, unit->position.x, unit->position.y) + unit->altitude;

        if (distance <= reach)
        {
            displace(session, Dice{game->rng}, p, i, distance, reach);
        }
    }

    if (!p->marked)
    {
        pulse_field::markField(&session->map, position);
    }

    p->marked = true;

    if (reach == 2)
    {
        markPulseNeighbors(&session->map, position);
    }

    p->phase = PulsePhase::Expanding;

    const int movingAction = p->state == finalState ? finalState : 0;
    p->action = p->state == 0 ? 4 : movingAction;
    p->frame = p->delay = 0;
}

void pulseDamage(BattleGame * game, const Pulse * pulse)
{
    combat::damageGround(*game, pulse->center, binary::signExtend(pulse->weapon->penetration), pulse->radius);
}

bool pulsa::finishExpanding(BattleGame * game, Pulse * p)
{
    pulseDamage(game, p);

    if ((p->state == 0) || (p->state == finalState))
    {
        pulse_field::snapshot(&game->session.map, p->center, p->snapshot, false);
        return false;
    }

    p->radius = 2;
    p->state = Dice{game->rng}.roll("impact_event:1") % finalState;
    p->phase = PulsePhase::Settling;
    return true;
}

/* Use the two rolls saved at displacement, but resolve armour on landing. A final pulse
   destroys ordinary units outright. */
void landPush(BattleGame * game, Unit * unit, const Push * push)
{
    const bool final = push->state == 5;
    const bool outer = final && (push->distance >= 3);
    const bool titan = final && !outer && ((unit->flags & unit_flag::titan) != 0U);
    constexpr int titanRolls = 6;
    int rolls = titan ? titanRolls : push->state + 1;

    if (outer)
    {
        rolls = static_cast<int>(push->hit % outerRoll > 1);
    }

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        scatterSquadMembers(game->session, *unit, CosmeticRandom{game->rng});

        if (!final && (binary::parity(push->impactRoll) == 0))
        {
            rolls = 0;
        }
        else if (!outer && (!final || ((unit->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry)))
        {
            combat::thinSquad(*game, unit);
            combat::casualty(*game, unit, "land_push:3");
            return;
        }
    }

    resolvePush(*game, unit, *push, rolls, final && !outer && !titan);
}
