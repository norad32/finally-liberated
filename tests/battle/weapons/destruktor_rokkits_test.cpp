#include "battle/weapons/launch.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <set>

using test_support::Impact;

TEST_CASE_METHOD(Impact, "Launch_Should_GiveDestruktorRokkitsRandomBlast", "[battle][weapons]")
{
    gun.flags = destruktorRokkits;
    std::set<int> blasts;

    for (uint32_t i = 0; i < 100; i++)
    {
        battle->shotCount = 0;
        weapon::launch(*game, *shooter, target, 0, -1, nullptr);
        blasts.insert(battle->shotCount == 0 ? 0 : battle->shots.front().area);
    }

    // Zero is a dud.
    CHECK(blasts == std::set{0, 2, 4, 6, 8});
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_HitUnitsNearby_If_DestruktorRokkitLands", "[battle][weapons]")
{
    // Neighbours are hit half of the time.
    Unit & neighbour = add(foe, 1, {.x = target->position.x, .y = target->position.y + 1});
    int hits = 0;

    for (uint32_t i = 0; i < 100; i++)
    {
        neighbour.flags &= ~unit_flag::destroyed;
        neighbour.detached = false;
        land(destruktorRokkits).area = 10;
        resolve();
        hits += (neighbour.flags & unit_flag::destroyed) != 0U ? 1 : 0;
    }

    CHECK(hits > 0);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_HitWithoutBlast_If_DestruktorRokkitWasDeflected", "[battle][weapons]")
{
    land(destruktorRokkits).land(combat::ImpactResult::Penetrated);
    resolve();
    CHECK(destroyed());
    CHECK(battle->blastCount == 0);
}
