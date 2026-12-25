#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace pulse_rules
{

constexpr int finalState = 5;
constexpr int fieldTerrain = 7;
constexpr int minimumRange = 12;
constexpr int rangeDivisor = 7;
constexpr int bottomMargin = 8;
constexpr int edgeLimit = 67;
constexpr int launchHeight = 8;
constexpr int delayMs = 80;
constexpr unsigned featureMask = 15U;
constexpr unsigned fieldHeight = 0x20U;

constexpr int longPauseMs = 850;
constexpr int shortPauseMs = 300;
constexpr int pixelsPerStep = 15;
constexpr int vehicleHeight = 8;
constexpr int startDelayMs = 1000;
constexpr int pulseRows = 32;
constexpr int pulseColumns = 16;
constexpr int effectDelayMs = 750;

} // namespace pulse_rules

namespace
{

int draw(Game * game, const char * site)
{
    return battleDrawAt(&game->rng, site);
}

Cell * fieldCell(Map * map, int x, int y)
{
    if (mapCell(map, x, y) == nullptr)
    {
        return nullptr;
    }

    return &map->cells.at((x * map->height) + y + map_limits::rowBias);
}

bool inField(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (cell != nullptr) && (board::terrainKind(cell->terrain) == pulse_rules::fieldTerrain);
}

} // namespace

namespace
{

void tracePulse(Game * game, Projectile * projectile, const Map * map, Position & end, int range, int & direction)
{
    int distance = pulse_rules::minimumRange;

    for (int i = 0; i < 2 * (range - pulse_rules::minimumRange) / pulse_rules::rangeDivisor; i++)
    {
        distance += (draw(game, "launch_special:1") % board::dieSides) + 1;
    }

    if (distance < range)
    {
        direction = board::opposite(direction);
    }

    for (int i = abs(range - distance); i != 0; i--)
    {
        const int y = end.y + step_y.at(binary::parity(end.x)).at(direction);

        if ((y < -1) || (y > map->height - pulse_rules::bottomMargin))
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

    if (((draw(game, "launch_special:5") % 3) != 0) || inField(map, end))
    {
        draw(game, "launch_special:6");
        draw(game, "launch_special:7");
        int d = binary::masked(draw(game, "launch_special:8"), board::directionMask);

        for (int n = map->width + map->height; (n != 0) && inField(map, end); n--)
        {
            if (end.y < 2)
            {
                d = 4;
            }
            else if (end.y > pulse_rules::edgeLimit)
            {
                d = 0;
            }

            if (end.x < 2)
            {
                d = 2;
            }
            else if (end.x > pulse_rules::edgeLimit)
            {
                d = board::west;
            }

            end.y += step_y.at(binary::parity(end.x)).at(d);
            end.x += step_x.at(d);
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

} // namespace

/* Roll distance first, then scatter. The Pulsa shift by four always clears the scatter
   length, but all three draws still occur. */
void launchPulsa(Game * game, Unit * unit, Projectile * projectile)
{
    const Map * map = &game->session.map;
    const Position from = unit->position;
    Position end = projectile->cell;
    const int range = staggeredDistance(from.x, from.y, end.x, end.y);

    if (range < pulse_rules::minimumRange)
    {
        unit->uses = binary::masked((unit->uses + weapon_bank::cost(2)), weapon_bank::all);
        return;
    }

    int direction = tileDirection(from.x, from.y, end.x, end.y, 0);
    tracePulse(game, projectile, map, end, range, direction);

    if (end.y > map->height - pulse_rules::bottomMargin)
    {
        end.y = map->height - pulse_rules::bottomMargin, projectile->clipped = true;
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
    projectile->height = pulse_rules::launchHeight;
    projectile->delay = pulse_rules::delayMs;
}

/* Overlapping fields keep the earlier snapshot for any cell already marked. Store just the
   two affected terrain components. */
namespace
{

void snapshot(Map * map, Position position, FieldSnapshot & saved, bool save)
{
    for (int i = 0; std::cmp_less(i, game_limits::pulseCells); i++)
    {
        const int x = position.x + (i % 5) - (i / 5);
        const int y = position.y - 2 + (((i / 5) + (i % 5) + static_cast<int>(binary::parity(position.x) == 0)) / 2);
        Cell * cell = fieldCell(map, x, y);

        if (cell == nullptr)
        {
            continue;
        }

        if (save && (board::terrainKind(cell->terrain) != pulse_rules::fieldTerrain))
        {
            saved.terrain.at(i) = board::terrainKind(cell->terrain);
            saved.height.at(i) = cell->feature >> 4U;
        }

        if (!save && (saved.terrain.at(i) != pulse_rules::fieldTerrain))
        {
            cell->terrain = (cell->terrain & ~board::terrainMask) | saved.terrain.at(i);
            cell->feature = (cell->feature & pulse_rules::featureMask) | (static_cast<unsigned>(saved.height.at(i)) << 4U);
        }
    }
}

void markField(Map * map, Position position)
{
    Cell * cell = fieldCell(map, position.x, position.y);

    if (cell != nullptr)
    {
        cell->terrain |= board::terrainMask;
    }

    for (int d = 0; d < board::directions; d++)
    {
        cell = fieldCell(map, position.x + step_x.at(d), position.y + step_y.at(binary::parity(position.x)).at(d));

        if (cell == nullptr)
        {
            continue;
        }

        cell->terrain |= board::terrainMask;
        cell->feature = (cell->feature & pulse_rules::featureMask) | pulse_rules::fieldHeight;
    }
}

/* Use the blast column's parity even after the moving unit crosses into a different
   column. */
void displace(Game * game, const Pulse * p, int index, int distance, int reach)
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
    Session * session = &game->session;
    const Map * map = &session->map;
    Unit * unit = &session->units.at(index);
    const Position position = p->center;
    const Position start = unit->position;
    const int d = (start.x == position.x) && (start.y == position.y)
                      ? draw(game, "impact_event:2") % 8
                      : tileDirection(position.x, position.y, start.x, start.y, 0);
    const int variant = (d * 3) + (draw(game, "impact_event:3") % 3);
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
        .pause =
            (p->state == 0) || (p->state == pulse_rules::finalState) ? pulse_rules::longPauseMs : pulse_rules::shortPauseMs,
    };
    Projectile * motion = &push->motion;
    motion->cell = start;
    motion->x = start.x * board::tilePixels;
    motion->y = screenY(map, start);
    motion->dx = (unit->position.x * board::tilePixels) + static_cast<int>(fixed) - motion->x;
    motion->dy = screenY(map, unit->position) + static_cast<int>(fixed) - motion->y;
    motion->steps = (abs(motion->dx) > abs(motion->dy) ? abs(motion->dx) : abs(motion->dy)) / pulse_rules::pixelsPerStep;
    motion->pulsa = true;
    motion->height = ((unit->flags & unit_flag::squad) != 0U) ? 0 : pulse_rules::vehicleHeight;
    push->hit = draw(game, "impact_event:4");
    push->impactRoll = draw(game, "impact_event:5");
    push->heading = board::heading(unitFrame(unit));

    if ((unit->flags & unit_flag::titan) == 0U)
    {
        push->heading = binary::masked((push->heading + ((binary::parity(draw(game, "impact_event:6")) != 0) ? 1 : -1)),
                                       board::directionMask);
    }

    motion->angle = ((unit->flags & unit_flag::squad) != 0U) ? board::heading(unitFrame(unit)) : push->heading;
}

} // namespace

void markPulseNeighbors(Map * map, Position center)
{
    for (int d = 0; d < board::directions; d += 2)
    {
        markField(map, ringCell(center, binary::parity(center.x), d));
    }
}

namespace
{

void detonate(Game * game, Pulse * p)
{
    Session * session = &game->session;
    const int reach = p->radius + static_cast<int>(p->state == 5);
    const Position position = p->center;
    snapshot(&session->map, p->center, p->snapshot, true);
    snapshot(&session->map, p->center, p->snapshot, false);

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
            displace(game, p, i, distance, reach);
        }
    }

    if (!p->marked)
    {
        markField(&session->map, position);
    }

    p->marked = true;

    if (reach == 2)
    {
        markPulseNeighbors(&session->map, position);
    }

    p->phase = PulsePhase::Expanding;

    const int movingAction = p->state == pulse_rules::finalState ? pulse_rules::finalState : 0;
    p->action = p->state == 0 ? 4 : movingAction;
    p->frame = p->delay = 0;
}

} // namespace

void startPulse(Game * game, const Projectile * shot)
{
    Battle * battle = game->session.battle.get();
    battle->pending = field_action::pause;
    battle->delay = pulse_rules::startDelayMs;

    if (shot->clipped || (battle->pulse_count == pulse_rules::pulseRows * pulse_rules::pulseColumns))
    {
        return;
    }

    const int d = shot->angle;
    Pulse * p = &battle->pulses.at(battle->pulse_count++);
    *p = Pulse{
        .weapon = shot->weapon,
        .center = shot->cell,
        .owner = game->session.turn,
        .state = draw(game, "pulsa_launch:1") % board::dieSides,
        .radius = 1,
        .direction = d,
        .action = (binary::masked(d, 3U) == 0) ? 3 : 1 + static_cast<int>(d >= 4),
    };
    p->snapshot.terrain.fill(pulse_rules::fieldTerrain);
    p->snapshot.height.fill(pulse_rules::fieldTerrain);
}

void combat_effects::markVortex(Map & map, Position center)
{
    markField(&map, center);
}

void combat_effects::scatterVortex(Game & game, Projectile & shot)
{
    auto & map = game.session.map;
    auto & end = shot.cell;

    if (((draw(&game, "launch_special:5") % 3) != 0) || inField(&map, end))
    {
        constexpr unsigned scatterMask = 9U;
        const auto first = static_cast<unsigned>(draw(&game, "launch_special:6") + 7);
        const auto second = static_cast<unsigned>(draw(&game, "launch_special:7"));
        int steps = static_cast<int>((first & second & scatterMask) >> 2U);
        const int direction = draw(&game, "launch_special:8") % board::directions;

        if (inField(&map, end) && (steps == 0))
        {
            steps++;
        }

        while (steps > 0)
        {
            end.y += step_y.at(binary::parity(end.x)).at(direction);
            end.x += step_x.at(direction);
            steps -= static_cast<int>(!inField(&map, end));
        }
    }

    const int bottom = map.height - pulse_rules::bottomMargin;
    shot.clipped = (end.x < 0) || (end.x >= map.width) || (end.y < -1) || (end.y > bottom);
    end.x = std::clamp(end.x, 0, map.width - 1);
    end.y = end.y < -1 ? -map_limits::rowBias : std::min(end.y, bottom);
    // The original snapshots terrain at launch, before other shots can change it.
    shot.snapshot.terrain.fill(pulse_rules::fieldTerrain);
    shot.snapshot.height.fill(pulse_rules::fieldTerrain);
    snapshot(&map, end, shot.snapshot, true);
}

void combat_effects::startVortex(Game & game, const Projectile & shot)
{
    auto & battle = *game.session.battle;

    if (shot.clipped || std::cmp_greater_equal(battle.pulse_count, battle.pulses.size()))
    {
        return;
    }

    battle.pending = field_action::pause;
    battle.delay = pulse_rules::startDelayMs;
    battle.pulses.at(battle.pulse_count++) = Pulse{
        .weapon = shot.weapon,
        .center = shot.cell,
        .owner = game.session.turn,
        .state = 3,
        .snapshot = shot.snapshot,
        .vortex = true,
    };
}

namespace
{

void driftVortex(Game & game, Pulse & field)
{
    auto & map = game.session.map;
    const auto from = field.center;
    const int direction = draw(&game, "barrage_event:1") % board::directions;
    const int distance = 1 + (draw(&game, "barrage_event:2") % 3);
    snapshot(&map, from, field.snapshot, false);

    for (int i = 0; i < distance; i++)
    {
        const int x = field.center.x + step_x.at(direction);
        const int y = field.center.y + step_y.at(binary::parity(field.center.x)).at(direction);

        if (mapCell(&map, x, y) == nullptr)
        {
            break;
        }

        field.center = Position{.x = x, .y = y};
    }

    snapshot(&map, field.center, field.snapshot, true);
    constexpr int step = 10;
    const int dx = (field.center.x - from.x) * board::tilePixels;
    const int dy = screenY(&map, field.center) - screenY(&map, from);
    field.drift = Projectile{
        .x = from.x * board::tilePixels,
        .y = screenY(&map, from),
        .dx = dx,
        .dy = dy,
        .steps = std::max(abs(dx), abs(dy)) / step,
        .height = pulse_rules::launchHeight,
        .missile = Missile::Vortex,
        .endHeight = board::elevationStep,
        .travelStep = step,
    };
    field.state = 3;
    field.delay = pulse_rules::delayMs;
    field.phase = PulsePhase::Drifting;
}

void resolveVortex(Game & game, Pulse & field)
{
    auto & battle = *game.session.battle;
    auto & map = game.session.map;

    if (battle.pending != field_action::turnEffects)
    {
        battle.pending = field_action::pause;
        battle.delay = pulse_rules::startDelayMs;
    }

    field.frame = field.delay = 0;

    if (field.state < 2)
    {
        snapshot(&map, field.center, field.snapshot, false);
        field.action = 2;
        field.phase = PulsePhase::Expiring;
        return;
    }

    markField(&map, field.center);
    combat_effects::vortexDamage(game, field);
    field.action = 1;

    if (field.state >= 4)
    {
        driftVortex(game, field);
        return;
    }

    field.state = draw(&game, "barrage_event:3") % board::dieSides;
    field.phase = PulsePhase::Settling;
}

void tickDrift(Game & game, Pulse & field, int elapsed)
{
    const auto & frames = game.session.battle->vortexArt.at(field.action);
    field.delay -= elapsed;

    while (field.delay <= 0)
    {
        if (field.drift.frame == field.drift.steps)
        {
            resolveVortex(game, field);
            return;
        }

        constexpr int driftFrames = 10;
        field.frame = field.drift.frame++ % driftFrames;
        field.delay += frames.at(field.frame).duration;
    }
}

bool tickPulse(Game * game, Pulse * p, int elapsed)
{
    Battle * battle = game->session.battle.get();

    if (p->phase == PulsePhase::Detonate)
    {
        detonate(game, p);
    }

    if (p->phase == PulsePhase::Drifting)
    {
        tickDrift(*game, *p, elapsed);
        return true;
    }

    const auto & frames = p->vortex ? battle->vortexArt.at(p->action) : battle->pulse_art.at(p->action);

    if (p->delay == 0)
    {
        p->delay = frames.at(p->frame).duration;
    }
    else
    {
        p->delay -= elapsed;
    }

    while (p->delay <= 0)
    {
        p->frame++;

        if (std::cmp_less(p->frame, frames.size()) && (frames.at(p->frame).count != 0))
        {
            p->delay += frames.at(p->frame).duration;
            continue;
        }

        p->frame = 0;

        /* Only the initial transition to continuous playback resets the step clock. */
        if ((p->phase == PulsePhase::Dormant) || (p->phase == PulsePhase::Armed))
        {
            p->delay += frames.front().duration;
            continue;
        }

        p->delay = 0;

        if (p->phase == PulsePhase::Expiring)
        {
            return false;
        }

        if (p->vortex && (p->phase == PulsePhase::Touchdown))
        {
            resolveVortex(*game, *p);
        }
        else if (p->phase == PulsePhase::Touchdown)
        {
            p->phase = PulsePhase::Detonate;
        }
        else if (p->phase == PulsePhase::Expanding)
        {
            pulseDamage(game, p);

            if ((p->state == 0) || (p->state == pulse_rules::finalState))
            {
                snapshot(&game->session.map, p->center, p->snapshot, false);
                return false;
            }

            p->radius = 2;
            p->state = draw(game, "impact_event:1") % pulse_rules::finalState;
            p->phase = PulsePhase::Settling;
        }
        else
        {
            p->phase = PulsePhase::Dormant;
            p->delay = frames.front().duration;
        }

        break;
    }

    return true;
}

/* The callback runs on the unit, after the newer effect sprites. */
void tickPush(Game * game, int index, int elapsed)
{
    Battle * battle = game->session.battle.get();
    Unit * unit = &game->session.units.at(index);
    Push * push = &battle->pushes.at(index);

    if (push->weapon == nullptr)
    {
        return;
    }

    if (!unit->detached)
    {
        if (push->pause > 0)
        {
            push->pause -= elapsed;
            return;
        }

        Projectile * motion = &push->motion;

        if (!motion->dropping)
        {
            motion->dropping = true;

            for (int j = 0; j < board::squadMembers; j++)
            {
                motion->drop_delay.at(j) = 1;
            }

            return;
        }

        if (advanceDrop(unit, motion, elapsed))
        {
            return;
        }

        landPush(game, unit, push);
    }

    push->weapon = nullptr;
    battle->push_count--;
}

} // namespace

void advancePulses(Game * game, int elapsed)
{
    Battle * battle = game->session.battle.get();
    bool active = false;

    for (int i = battle->pulse_count - 1; i >= 0; i--)
    {
        Pulse * p = &battle->pulses.at(i);

        if (!tickPulse(game, p, elapsed))
        {
            battle->pulse_count--;
            const auto rest = std::span{battle->pulses}.subspan(i + 1, battle->pulse_count - i);
            memmove(p, rest.data(), rest.size_bytes());
        }
        else if (p->phase < PulsePhase::Dormant)
        {
            active = true;
        }
    }

    if (battle->push_count != 0)
    {
        for (int i = game->session.count - 1; i >= 0; i--)
        {
            tickPush(game, i, elapsed);
        }
    }

    if (battle->effect_busy && !active && (battle->push_count == 0))
    {
        battle->effect_busy = false;
        battle->last_effect = game->now;
    }
}

/* Only the incoming owner's effects are armed. Start at most one on each slow poll, using
   unscaled time between completions. */
void pollPulses(Game * game)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if (battle->effect_busy || (game->now - battle->last_effect < pulse_rules::effectDelayMs))
    {
        return;
    }

    for (int i = 0; i < battle->pulse_count; i++)
    {
        Pulse * p = &battle->pulses.at(i);

        if (p->phase != PulsePhase::Armed)
        {
            continue;
        }

        centerView(session, p->center.x, p->center.y);
        boundView(session);
        battle->effect_busy = true;
        p->phase = PulsePhase::Touchdown;
        /* Arming does not pause the sprite. Reissuing the Pulsa pose at the same anchor
           clears the delay but retains the next SET step. Vortex changes altitude. */
        const auto & frames = battle->pulse_art.front();
        const int next = p->frame + 1;
        const bool resume = !p->vortex && (p->action == 0) && (p->delay != 0) && std::cmp_less(next, frames.size()) &&
                            (frames.at(next).count != 0);
        p->frame = resume ? next : 0;
        p->delay = 0;
        p->action = static_cast<int>(p->vortex);
        return;
    }

    battle->pending = battle->withdraw_after_effects ? field_action::withdraw : field_action::handover;

    if (battle->withdraw_after_effects)
    {
        battle->no_selection = true;
    }
    else if (!battle->no_selection)
    {
        const Position pos = session->units.at(session->selected).position;
        centerView(session, pos.x, pos.y);
        boundView(session);
    }
}
