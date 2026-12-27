#include "battle/weapons/vortex_missile.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/launch.hpp"
#include "battle/weapons/missile.hpp"
#include "battle/weapons/pulse_field.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdlib>
#include <utility>

void weapon_effects::launchVortex(BattleGame & game, const Unit & unit, Projectile & shot)
{
    shot.missile = Missile::Vortex;
    combat_effects::scatterVortex(game, shot);
    missile::launch(game, unit, shot);
}

void combat_effects::markVortex(Map & map, Position center)
{
    pulse_field::markField(&map, center);
}

void combat_effects::scatterVortex(BattleGame & game, Projectile & shot)
{
    auto & map = game.session.map;
    auto & end = shot.cell;

    if (((Dice{game.rng}.roll("launch_special:5") % 3) != 0) || pulse_field::inField(&map, end))
    {
        constexpr unsigned scatterMask = 9U;
        const auto first = static_cast<unsigned>(Dice{game.rng}.roll("launch_special:6") + 7);
        const auto second = static_cast<unsigned>(Dice{game.rng}.roll("launch_special:7"));
        int steps = static_cast<int>((first & second & scatterMask) >> 2U);
        const int direction = Dice{game.rng}.roll("launch_special:8") % board::directions;

        if (pulse_field::inField(&map, end) && (steps == 0))
        {
            steps++;
        }

        while (steps > 0)
        {
            end = board::adjacent(end, direction);
            steps -= static_cast<int>(!pulse_field::inField(&map, end));
        }
    }

    const int bottom = map.height - pulse_field::bottomMargin;
    shot.clipped = (end.x < 0) || (end.x >= map.width) || (end.y < -1) || (end.y > bottom);
    end.x = std::clamp(end.x, 0, map.width - 1);
    end.y = end.y < -1 ? -map_limits::rowBias : std::min(end.y, bottom);
    // The original snapshots terrain at launch, before other shots can change it.
    shot.snapshot.terrain.fill(board::fieldTerrain);
    shot.snapshot.height.fill(board::fieldTerrain);
    pulse_field::snapshot(&map, end, shot.snapshot, true);
}

void combat_effects::startVortex(BattleGame & game, const Projectile & shot)
{
    auto & battle = *game.session.battle;

    if (shot.clipped || std::cmp_greater_equal(battle.pulse_count, battle.pulses.size()))
    {
        return;
    }

    battle.phase.pause(pulse_field::startDelayMs);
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

void vortexLoss(BattleGame & game, Unit & unit)
{
    // Vortex victims make the usual loss sound, but never roll a falling
    // direction or enter the saved wreck list. The burst has its own lifetime.
    const bool infantry = (unit.unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry;

    while (infantry && (combat_rules::survivors(&unit) > 1))
    {
        combat::removeMember(game, &unit, false);
        game.events(battle_event::MemberLost{.unitIndex = game.session.unitIndex(&unit)});
    }

    const char * site = infantry ? "barrage_event:1" : "barrage_event:2";

    if (!infantry && ((unit.flags & unit_flag::titan) != 0U))
    {
        site = "barrage_event:3";
    }

    game.events(battle_event::ActionTraced{.site = site, .unitIndex = game.session.unitIndex(&unit)});

    if ((unit.flags & unit_flag::destroyed) == 0U)
    {
        combat::removeMember(game, &unit, false);
        game.events(battle_event::MemberLost{.unitIndex = game.session.unitIndex(&unit)});
    }

    if (!infantry)
    {
        game.events(battle_event::VehicleSwallowed{.unitIndex = game.session.unitIndex(&unit)});
    }
}

void vortexHits(BattleGame & game, Unit & titan, const Weapon * weapon)
{
    const int rolls = 1 + (Dice{game.rng}.roll("barrage_event:4") % 5);
    combat::Point point;

    for (int i = 0; i < rolls; i++)
    {
        const auto result = combat::impact(game, &titan, &titan, weapon, point);

        if (result == combat::ImpactResult::Intercepted)
        {
            game.events(battle_event::ShieldHit{.unitIndex = game.session.unitIndex(&titan)});
            combat_effects::shieldHit(&game, &titan, weapon, true);
        }
        else if (result == combat::ImpactResult::Penetrated)
        {
            if (combat::absorbDamage(game, &titan, 1))
            {
                game.events(battle_event::ArmourHit{.unitIndex = game.session.unitIndex(&titan)});
            }
            else
            {
                vortexLoss(game, titan);
            }
        }
    }
}

void driftVortex(BattleGame & game, Pulse & field)
{
    auto & map = game.session.map;
    const auto from = field.center;
    const int direction = Dice{game.rng}.roll("barrage_event:1") % board::directions;
    const int distance = 1 + (Dice{game.rng}.roll("barrage_event:2") % 3);
    pulse_field::snapshot(&map, from, field.snapshot, false);

    for (int i = 0; i < distance; i++)
    {
        const Position next = board::adjacent(field.center, direction);

        if (mapCell(&map, next.x, next.y) == nullptr)
        {
            break;
        }

        field.center = Position{.x = next.x, .y = next.y};
    }

    pulse_field::snapshot(&map, field.center, field.snapshot, true);
    constexpr int step = 10;
    const int dx = (field.center.x - from.x) * board::tilePixels;
    const int dy = screenY(&map, field.center) - screenY(&map, from);
    field.drift = Projectile{
        .x = from.x * board::tilePixels,
        .y = screenY(&map, from),
        .dx = dx,
        .dy = dy,
        .steps = std::max(abs(dx), abs(dy)) / step,
        .height = pulse_field::launchHeight,
        .missile = Missile::Vortex,
        .endHeight = board::elevationStep,
        .travelStep = step,
    };
    field.state = 3;
    field.delay = pulse_field::delayMs;
    field.phase = PulsePhase::Drifting;
}

} // namespace

void combat_effects::vortexDamage(BattleGame & game, const Pulse & field)
{
    auto & session = game.session;

    for (int i = 0; i < session.count; i++)
    {
        auto & unit = session.units.at(i);

        if (((unit.flags & unit_flag::inactive) != 0U) ||
            (staggeredDistance(unit.position.x, unit.position.y, field.center.x, field.center.y) + unit.altitude > 1))
        {
            continue;
        }

        if ((unit.flags & unit_flag::titan) == 0U)
        {
            vortexLoss(game, unit);
        }
        else
        {
            vortexHits(game, unit, field.weapon);
        }
    }
}

void vortex::resolve(BattleGame & game, Pulse & field)
{
    auto & battle = *game.session.battle;
    auto & map = game.session.map;

    if (!battle.phase.is(Phase::FieldsActive))
    {
        battle.phase.pause(pulse_field::startDelayMs);
    }

    field.frame = field.delay = 0;

    if (field.state < 2)
    {
        pulse_field::snapshot(&map, field.center, field.snapshot, false);
        field.action = 2;
        field.phase = PulsePhase::Expiring;
        return;
    }

    pulse_field::markField(&map, field.center);
    combat_effects::vortexDamage(game, field);
    field.action = 1;

    if (field.state >= 4)
    {
        driftVortex(game, field);
        return;
    }

    field.state = Dice{game.rng}.roll("barrage_event:3") % board::dieSides;
    field.phase = PulsePhase::Settling;
}

void vortex::tickDrift(BattleGame & game, Pulse & field, int elapsed)
{
    const auto & times = game.session.battle->timing.vortex.at(field.action);
    field.delay -= elapsed;

    while (field.delay <= 0)
    {
        if (field.drift.frame == field.drift.steps)
        {
            resolve(game, field);
            return;
        }

        constexpr int driftFrames = 10;
        field.frame = field.drift.frame++ % driftFrames;
        field.delay += times.ms.at(field.frame);
    }
}
