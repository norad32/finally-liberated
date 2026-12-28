#pragma once

#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <cstdint>

namespace test_support
{

// Shots land on the target with the next tick.
struct Impact : TwoUnits
{
    UnitType titan{.cost = 500, .flags = 0x70U, .hits = 10};

    Impact()
    {
        // Paved ground keeps blasts from leaving craters.
        std::ranges::fill(session->map.tiles.view(), Tile{.terrain = board::difficultTerrain});
        target->flags |= 1U;
    }

    static constexpr uint32_t shell = weapon_flag::indirectClass;
    static constexpr uint32_t lifta = weapon_flag::effectClass | weapon_flag::liftaDroppa;
    static constexpr uint32_t barrage = weapon_flag::specialClass | 1U;
    static constexpr uint32_t warp = weapon_flag::specialClass | 2U;
    static constexpr uint32_t destruktorRokkits = weapon_flag::specialClass | 6U;

    Projectile & land(uint32_t weaponFlags = 0U)
    {
        gun.flags = weaponFlags;
        Projectile & shot = battle->shots.at(battle->shotCount++);
        shot = Projectile{.weapon = &gun, .target = 1, .tile = target->position, .flight = {.remaining = 1, .sheet = -1}};
        return shot;
    }

    void hit(combat::ImpactResult result = combat::ImpactResult::Penetrated)
    {
        land().land(result);
        resolve();
    }

    void resolve() { advanceProjectiles(*game, 1); }

    void makeTitan()
    {
        target->unitType = &titan;
        target->flags |= unit_flag::titan | unit_flag::multipleHits;
    }

    void makeSquad()
    {
        foe.flags = unit_type_flag::infantry;
        target->flags |= unit_flag::squad;
        target->squadMemberDelays = {1, 1, 1, 1, 1};
    }

    [[nodiscard]] int squadMembers() const
    {
        return static_cast<int>(std::ranges::count_if(target->squadMemberDelays, [](int n) { return n != 0; }));
    }
    [[nodiscard]] bool destroyed() const { return (target->flags & unit_flag::destroyed) != 0U; }
};

} // namespace test_support
