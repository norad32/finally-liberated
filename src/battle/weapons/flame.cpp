#include "battle/board/occupancy.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <vector>

namespace
{

constexpr int narrowSteps = 2;

// Moves the tip of the flame to the next tile.
void startSegment(Flight & flight, Pixel from, Pixel to, int height, int delay)
{
    flight.x = from.x;
    flight.y = from.y;
    flight.dx = to.x - from.x;
    flight.dy = to.y - from.y;
    flight.height = height;
    flight.endHeight = board::elevationStep;
    flight.travelStep = Flight::flameStep;
    flight.steps = (std::max(abs(flight.dx), abs(flight.dy)) / flight.travelStep) + 1;
    flight.frame = 0;
    flight.remaining = delay;
}

void addFire(Battle & battle, Pixel point)
{
    battle.fires.push_back(Fire{.x = point.x, .y = point.y});
}

void addFireBetween(Battle & battle, Dice dice, Pixel from, Pixel to)
{
    if (binary::parity(dice.roll("flame_event:1")) != 0)
    {
        addFire(battle, {.x = from.x - ((from.x - to.x) / 2), .y = from.y - ((from.y - to.y) / 2)});
    }
}

// Each model of an infantry squad can burn. Anything else is hit once.
void burnUnit(BattleGame & game, const Unit & attacker, Unit & unit, const Weapon & weapon)
{
    const Battlefield & battlefield = game.battlefield;
    const bool eachModel = unit.isSquad() && unit.unitType->isInfantry();

    for (int left = eachModel ? combat::survivors(unit) : 1; left > 0; left--)
    {
        if (Dice{game.rng}.roll("sweep_cell:1") % board::percent > hitChance(battlefield, attacker, unit, 0))
        {
            continue;
        }

        const auto result = combat::impact(game, &attacker, unit, weapon).result;

        if (result == combat::ImpactResult::Penetrated)
        {
            if (eachModel)
            {
                combat::casualty(game, unit, "sweep_cell:1");
            }
            else if (combat::absorbDamage(game, unit, 1))
            {
                game.events(battle_event::ArmourHit{.unitIndex = battlefield.unitIndex(unit)});
            }
            else
            {
                combat::impactLoss(game, unit, "sweep_cell:1");
            }
        }
        else if ((result == combat::ImpactResult::Intercepted) && !eachModel)
        {
            game.events(battle_event::ShieldHit{.unitIndex = battlefield.unitIndex(unit)});
            combat::shieldHit(game, unit, weapon, true);
        }
    }
}

void burnTile(BattleGame & game, Projectile & shot, Position tile)
{
    Battlefield & battlefield = game.battlefield;

    for (int i = 0; i < battlefield.count; i++)
    {
        Unit & unit = battlefield.units.at(i);

        if ((occupancyAt(unit, tile.x, tile.y, false, battlefield.viewer) == 0U) || (unit.altitude > 0))
        {
            continue;
        }

        if (i == shot.source)
        {
            return;
        }

        // A large unit covers several tiles, but burns only once.
        if (unit.unitType->isWide())
        {
            auto & burned = std::get<FlameShot>(shot.data).burned;

            if (burned.test(static_cast<size_t>(i)))
            {
                return;
            }

            burned.set(static_cast<size_t>(i));
        }

        burnUnit(game, battlefield.units.at(shot.source), unit, *shot.weapon);
    }
}

// The flame also covers the two tiles diagonally behind its tip.
void burnWidely(BattleGame & game, Projectile & shot)
{
    constexpr std::array turns{3, 5};
    const Map & map = game.battlefield.map;
    Battle & battle = *game.battlefield.battle;
    const Position tile = shot.cell;
    const Pixel center = combat::tilePoint(map, tile);
    Pixel last = center;
    burnTile(game, shot, tile);

    for (const int turn : turns)
    {
        const Position side = board::adjacent(tile, board::heading(shot.flight.angle + turn));

        if (mapCell(map, side.x, side.y) == nullptr)
        {
            continue;
        }

        const Pixel flank = combat::tilePoint(map, side);

        if (std::get<FlameShot>(shot.data).step > narrowSteps)
        {
            addFire(battle, flank);
        }

        addFireBetween(battle, Dice{game.rng}, last, flank);

        if (turn == turns.back())
        {
            addFireBetween(battle, Dice{game.rng}, center, flank);
        }

        burnTile(game, shot, side);
        last = flank;
    }
}

// Where the flame leaves the map.
Pixel beyondMap(Pixel center, int direction)
{
    return {
        .x = center.x + (board::tilePixels * step_x.at(direction)),
        .y = center.y + (board::halfTile * (step_y.front().at(direction) + step_y.at(1).at(direction))),
    };
}

} // namespace

void weapon::fireFlame(const BattleGame & game, const Unit & attacker, Projectile & shot)
{
    constexpr int startMs = 80;
    const Battlefield & battlefield = game.battlefield;
    const Map & map = battlefield.map;
    Battle & battle = *battlefield.battle;
    const int direction = board::heading(attacker.position.facing);
    const Pixel offset = weapon::mountOffset(attacker, 0, direction);
    const Pixel origin = combat::tilePoint(map, attacker.position);
    const Pixel muzzle{.x = origin.x + offset.x, .y = origin.y + offset.y};
    const Pixel aim = combat::tilePoint(map, shot.cell);
    const Position first = board::adjacent(attacker.position, direction);
    const bool onMap = mapCell(map, first.x, first.y) != nullptr;
    shot.cell = onMap ? first : attacker.position;
    shot.data = FlameShot{};
    shot.flight.angle = direction;
    shot.flight.sheet = battle.timing.flameSheet;
    const int height = binary::signExtend(attacker.unitType->offsets.front().at(2));
    startSegment(shot.flight, muzzle, onMap ? combat::tilePoint(map, first) : aim, height, startMs);
    battle.areaFocus = shot.cell;

    if (const int span = combat::longestSide(muzzle, aim); span > combat::shortSpan)
    {
        const int frameMs = shot.flight.sheet < 0 ? 0 : battle.timing.missiles.at(shot.flight.sheet).flight.front().ms.front();
        battle.phase.followToTile(frameMs * ((span / Flight::flameStep) + 1) / 2);
    }
}

bool weapon::landFlame(BattleGame & game, Projectile & shot)
{
    constexpr int nextMs = 70;
    constexpr int fireHeight = 8;
    constexpr int endMs = 1000;
    const Map & map = game.battlefield.map;
    Battle & battle = *game.battlefield.battle;
    const Pixel center = combat::tilePoint(map, shot.cell);
    const Position next = board::adjacent(shot.cell, shot.flight.angle);
    const bool onMap = mapCell(map, next.x, next.y) != nullptr;
    const int range = shot.weapon->range;
    int & step = std::get<FlameShot>(shot.data).step;

    // The last segment leads off the map.
    if (!onMap)
    {
        step = std::max(step, range - 1);
    }

    const bool narrow = step < narrowSteps;

    if (!narrow && (step >= range))
    {
        battle.phase.pause(endMs);
        return false;
    }

    addFire(battle, center);

    if (narrow)
    {
        burnTile(game, shot, shot.cell);
    }
    else
    {
        burnWidely(game, shot);
    }

    startSegment(
        shot.flight, center, onMap ? combat::tilePoint(map, next) : beyondMap(center, shot.flight.angle), fireHeight, nextMs);
    shot.cell = onMap ? next : shot.cell;
    step++;
    return true;
}

namespace
{

// Returns false once the fire is out.
bool advanceFire(BattleGame & game, Fire & fire, int elapsed)
{
    const BattleTiming & timing = game.battlefield.battle->timing;
    const auto & times = fire.embers ? timing.embers.at(fire.action) : timing.fire;

    if (times.count == 0)
    {
        return false;
    }

    if (fire.delay == 0)
    {
        fire.delay = times.ms.front();
        return true;
    }

    fire.delay -= elapsed;

    while (fire.delay <= 0)
    {
        if (++fire.frame == times.count)
        {
            fire.frame = 0;

            if (--fire.cycles == 0)
            {
                break;
            }
        }

        fire.delay += times.ms.at(fire.frame);
    }

    if ((fire.cycles != 0) || fire.embers)
    {
        return fire.cycles != 0;
    }

    const Dice dice{game.rng};
    fire.embers = true;
    fire.cycles = 1 + (dice.roll("flame_spark:1") % 3);
    fire.action = dice.roll("flame_spark:2") % 3;
    fire.delay = 0;
    return true;
}

} // namespace

void weapon::advanceFires(BattleGame & game, int elapsed)
{
    std::vector<Fire> & fires = game.battlefield.battle->fires;

    // The newest fire comes first, as with shots.
    for (size_t i = fires.size(); i > 0; i--)
    {
        if (!advanceFire(game, fires.at(i - 1), elapsed))
        {
            fires.erase(fires.begin() + static_cast<std::ptrdiff_t>(i - 1));
        }
    }
}
