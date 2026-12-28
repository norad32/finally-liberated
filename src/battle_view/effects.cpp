#include "fl/battle_view/effects.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/battle_view.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace
{

constexpr int footprintBytes = 6;
constexpr int smokeCycles = 20;
constexpr int effectFrames = game_limits::effectFrames;
constexpr int lastSmokeFrame = effectFrames + game_limits::wreckFrames;
constexpr size_t dustSlots = 256;
constexpr size_t smokeSlots = 64;
constexpr size_t explosionSlots = 32;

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
void raiseDust(const Session & session, const Structure & structure)
{
    std::vector<Cloud> & dust = session.battleView->effects.dust;
    int left = session.map.width;
    int right = -1;
    Reader cells = structure.footprint;

    while (cells.left != 0U)
    {
        const int x = structure.x + static_cast<int16_t>(word(&cells));
        take(&cells, footprintBytes);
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

            if (mapCell(session.map, x, y) == nullptr)
            {
                continue;
            }

            if (dust.size() == dustSlots)
            {
                return;
            }

            const Pixel point = combat::tilePoint(session.map, {.x = x, .y = y, .facing = 0});
            dust.push_back(Cloud{
                .x = point.x,
                .y = point.y - rise,
                .height = rise,
                .action = static_cast<int>(structure.collapseAction),
            });
        }
    }
}

template <typename Unseen>
void show(const Game & /*game*/, const Unseen & /*event*/)
{
}

void show(Game & game, const battle_event::ShieldHeld & event)
{
    // The sheet's thousands digit selects the flash, independently of regeneration.
    constexpr int orkBank = 3;
    const int sheet = game.session.units.at(event.unitIndex).unitType->key / 1000;
    const int bank = (sheet % 10 == orkBank) ? 1 : 0;
    game.session.battleView->effects.shields.push_back(ShieldFlash{.unitIndex = event.unitIndex, .bank = bank});
}

// The detached field plays its final sequence at the wreck.
void show(Game & game, const battle_event::ForceFieldLost & event)
{
    game.session.battleView->effects.shields.push_back(
        ShieldFlash{.unitIndex = event.unitIndex, .bank = ShieldFlash::dragster});
}

void show(Game & game, const battle_event::HullDamaged & event)
{
    constexpr int cycles = 100;
    constexpr int spread = 9;
    constexpr int bias = 5;
    const CosmeticRandom random{game.rng};
    const unsigned offset = game.session.units.at(event.unitIndex).unitType->damage.front();
    HullSmoke smoke{
        .unitIndex = event.unitIndex,
        .depth = static_cast<int>(offset >> binary::highByteShift),
        .cycles = cycles,
    };
    smoke.dy = static_cast<int8_t>(offset >> binary::wordBits) + (random.draw("critical_hit:1") % spread) - 4;
    /* The one-pixel offset forces a refresh of the first channel. */
    smoke.dx = static_cast<int8_t>(offset >> binary::byteBits) + (random.draw("critical_hit:2") % spread) - bias;
    game.session.battleView->effects.hullSmoke.push_back(smoke);
}

// The burst at a destroyed part is independent of the longer smoke plume at the point of impact.
void show(Game & game, const battle_event::PartDestroyed & event)
{
    game.session.battleView->effects.hullSmoke.push_back(HullSmoke{
        .unitIndex = event.unitIndex,
        .cycles = smokeCycles,
        .channel = event.channel,
        .bursting = true,
    });
}

void show(Game & game, const battle_event::VehicleWrecked & event)
{
    game.session.battleView->effects.doomed.push_back({.unitIndex = event.unitIndex, .fallenIndex = event.fallenIndex});
}

void show(Game & game, const battle_event::WreckIgnited & event)
{
    game.session.battleView->effects.wreckFires.push_back(
        {.fallenIndex = event.fallenIndex, .animation = {.cycles = smokeCycles}});
}

void show(Game & game, const battle_event::BikeDestroyed & event)
{
    game.session.battleView->effects.looseBursts.push_back(LooseBurst{
        .x = event.x,
        .y = event.y,
        .animation = {.cycles = smokeCycles},
    });
}

void show(Game & game, const battle_event::VehicleSwallowed & event)
{
    const Position position = game.session.units.at(event.unitIndex).position;
    game.session.battleView->effects.looseBursts.push_back(LooseBurst{
        .x = position.x * board::tilePixels,
        .y = screenY(game.session.map, position),
        .animation = {.cycles = smokeCycles},
    });
}

void show(const Game & game, const battle_event::StructureCollapsed & event)
{
    constexpr int collapsePage = 999;

    if ((event.structure->collapseSet == collapsePage) && (event.structure->collapseAction < game_limits::collapseStages))
    {
        raiseDust(game.session, *event.structure);
    }
}

void show(Game & game, const battle_event::SmokeTrailed & event)
{
    std::vector<Smoke> & smoke = game.session.battleView->effects.smoke;

    if (smoke.size() < smokeSlots)
    {
        smoke.push_back(
            {.x = event.x, .y = event.y, .height = event.height, .direction = event.direction, .sheet = event.sheet});
    }
}

void show(Game & game, const battle_event::BlastSpread & event)
{
    exposeImpact(game.session, Blast{.x = event.x, .y = event.y, .frame = event.frame});
}

/* A vehicle hit leaves a one-shot explosion followed by twenty smoke cycles. Neither
   effect holds up the battle phase. */
void tickBurst(const BattleView & view, VehicleBurst & burst, int elapsed)
{
    if (burst.cycles == 0)
    {
        return;
    }

    if (burst.delay == 0)
    {
        burst.delay = (burst.frame != 0) ? view.wreck_smoke.front().duration : view.explosion.front().duration;
    }
    else
    {
        burst.delay -= elapsed;
    }

    while (burst.delay <= 0)
    {
        burst.frame++;

        if (burst.frame == effectFrames)
        {
            /* The newly allocated smoke sprite starts next tick. */
            burst.delay = 0;
            break;
        }

        if (burst.frame == lastSmokeFrame)
        {
            if ((--burst.cycles) == 0)
            {
                break;
            }

            burst.frame = effectFrames;
        }

        const Pose & pose =
            burst.frame < effectFrames ? view.explosion.at(burst.frame) : view.wreck_smoke.at(burst.frame - effectFrames);
        burst.delay += pose.duration;
    }
}

void advanceFires(BattleView & view, int elapsed)
{
    const auto burnsOut = [&view, elapsed](auto & fire)
    {
        tickBurst(view, fire.animation, elapsed);
        return fire.animation.cycles == 0;
    };

    std::erase_if(view.effects.wreckFires, burnsOut);
    std::erase_if(view.effects.looseBursts, burnsOut);
}

void advanceDust(BattleView & view, int elapsed)
{
    const auto settles = [&view, elapsed](Cloud & cloud)
    {
        constexpr int collapseFrames = 7;
        const auto & steps = view.collapse.at(cloud.action);

        if (cloud.delay == 0)
        {
            cloud.delay = steps.front().duration;
        }
        else
        {
            cloud.delay -= elapsed;
        }

        while (cloud.delay <= 0)
        {
            cloud.frame++;

            if ((cloud.frame >= collapseFrames) || (steps.at(cloud.frame).count == 0))
            {
                return true;
            }

            cloud.delay += steps.at(cloud.frame).duration;
        }

        return steps.at(cloud.frame).count == 0;
    };

    std::erase_if(view.effects.dust, settles);
}

void advanceHullSmoke(Session & session, int elapsed)
{
    BattleView & view = *session.battleView;

    for (HullSmoke & puff : view.effects.hullSmoke)
    {
        if ((session.units.at(puff.unitIndex).flags & unit_flag::destroyed) != 0U)
        {
            puff.cycles = 0;
            continue;
        }

        const auto steps = puff.bursting ? std::span<const Pose>{view.collapse.at(2)} : std::span<const Pose>{view.hull_smoke};

        if (puff.delay == 0)
        {
            puff.delay = steps.front().duration;
        }
        else
        {
            puff.delay -= elapsed;
        }

        while (puff.delay <= 0)
        {
            puff.frame++;

            if (std::cmp_greater_equal(puff.frame, steps.size()) || (steps.subspan(puff.frame).front().count == 0))
            {
                puff.frame = 0;

                if (puff.bursting)
                {
                    // The callback creates a new attached sprite for the next tick.
                    puff.bursting = false;
                    puff.delay = 0;
                    break;
                }

                if ((--puff.cycles) == 0)
                {
                    break;
                }
            }

            puff.delay += steps.subspan(puff.frame).front().duration;
        }
    }

    std::erase_if(view.effects.hullSmoke, [](const HullSmoke & puff) { return puff.cycles == 0; });
}

void advanceSmoke(const BattleTiming & timing, BattleView & view, int elapsed)
{
    const auto fades = [&timing, elapsed](Smoke & puff)
    {
        const auto & times = timing.missiles.at(puff.sheet).flight.at(puff.direction);

        if (puff.remaining == 0)
        {
            puff.remaining = times.ms.front();
        }
        else
        {
            puff.remaining -= elapsed;
        }

        while ((puff.remaining <= 0) && (++puff.frame < times.count))
        {
            puff.remaining += times.ms.at(puff.frame);
        }

        return puff.frame >= times.count;
    };

    std::erase_if(view.effects.smoke, fades);
}

void advanceExplosions(BattleView & view, int elapsed)
{
    const auto ends = [&view, elapsed](Blast & burst)
    {
        burst.remaining -= elapsed;

        while ((burst.remaining <= 0) && (++burst.frame < effectFrames))
        {
            burst.remaining += view.explosion.at(burst.frame).duration;
        }

        return burst.frame >= effectFrames;
    };

    std::erase_if(view.effects.explosions, ends);
}

void advanceShields(BattleView & view, int elapsed)
{
    std::erase_if(view.effects.shields,
                  [&view, elapsed](ShieldFlash & flash)
                  {
                      const auto & frames = view.shieldArt.at(flash.bank);

                      if (flash.delay == 0)
                      {
                          flash.delay = frames.front().duration;
                      }
                      else
                      {
                          flash.delay -= elapsed;
                      }

                      while (flash.delay <= 0)
                      {
                          flash.frame++;

                          if (std::cmp_greater_equal(flash.frame, frames.size()))
                          {
                              return true;
                          }

                          flash.delay += frames.at(flash.frame).duration;
                      }

                      return false;
                  });
}

void explodeParts(Session & session, CosmeticRandom random, const DoomedVehicle & doomed)
{
    constexpr int flashOffset = 10;
    std::vector<Blast> & explosions = session.battleView->effects.explosions;
    const Fallen & wreck = session.battle->fallen.at(doomed.fallenIndex);
    const Unit & unit = session.units.at(doomed.unitIndex);
    const UnitArt & art = *unit.art;
    const Pose & pose = art.idle.at(art.start.at(board::heading(unitFrame(unit))) + session.viewOf(unit).poseFrame.at(4));

    for (int i = 1; i < art.channels; i++)
    {
        const Sprite & part = pose.layers.at(i);
        const int delay = 100 + (random.draw("death_event:1") % 200);

        if (explosions.size() < explosionSlots)
        {
            explosions.push_back(
                {.x = wreck.x + part.dx, .y = wreck.y + part.dy - flashOffset, .frame = -1, .remaining = delay});
        }
    }
}

void explodeDoomed(Game & game)
{
    // Vehicles hit by the same splash explode in the reverse order of their hits.
    for (const DoomedVehicle & vehicle : std::exchange(game.session.battleView->effects.doomed, {}) | std::views::reverse)
    {
        explodeParts(game.session, CosmeticRandom{game.rng}, vehicle);
    }
}

} // namespace

void battle_effects::listen(Game & game)
{
    game.events.add([&game](const Event & event)
                    { std::visit([&game](const auto & occurred) { show(game, occurred); }, event); });
}

void battle_effects::beforePulses(const Game & game, int elapsed)
{
    BattleView & view = *game.session.battleView;
    advanceShields(view, elapsed);
    advanceFires(view, elapsed);
}

// A pulse can start effects that already move in the same tick.
// Those of a shot start with the next one.
void battle_effects::afterPulses(Game & game, int elapsed)
{
    BattleView & view = *game.session.battleView;
    advanceDust(view, elapsed);
    advanceHullSmoke(game.session, elapsed);
    advanceSmoke(game.session.battle->timing, view, elapsed);
    advanceExplosions(view, elapsed);
}

void battle_effects::afterShots(Game & game)
{
    explodeDoomed(game);
}

void battle_effects::advance(Game & game, int elapsed)
{
    const Battle & battle = *game.session.battle;
    beforePulses(game, elapsed);

    if ((battle.pulseCount != 0) || (battle.pushCount != 0))
    {
        advancePulses(game, elapsed);
    }

    afterPulses(game, elapsed);
    advanceProjectiles(game, elapsed);
    afterShots(game);
}
