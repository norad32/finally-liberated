#include "fl/battle/event.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/render/sprites.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>

namespace
{

struct Effects : test_support::Skirmish
{
    static constexpr int frameMs = 10;

    Effects()
    {
        for (Pose & pose : session->battleView->explosion)
        {
            pose.duration = frameMs;
        }

        for (Pose & pose : session->battleView->wreck_smoke)
        {
            pose.duration = frameMs;
        }
    }

    [[nodiscard]] BattleEffects & effects() const { return session->battleView->effects; }

    int ticksUntilQuiet()
    {
        int ticks = 0;

        while (effects().active() && (ticks < 1000))
        {
            battle_effects::advance(*game, frameMs);
            ticks++;
        }

        return ticks;
    }
};

} // namespace

TEST_CASE_METHOD(Effects, "Advance_Should_LetWreckBurnOut", "[battle_view][effects]")
{
    game->events(battle_event::WreckIgnited{.fallenIndex = 0});
    REQUIRE(effects().active());
    // Five frames of explosion, twenty rounds of six frames of smoke, and a first tick for each of the two.
    CHECK(ticksUntilQuiet() == 5 + (20 * 6) + 2);
}

TEST_CASE_METHOD(Effects, "Advance_Should_ExplodeEachPart_If_VehicleIsWrecked", "[battle_view][effects]")
{
    art->channels = 3;
    game->events(battle_event::VehicleWrecked{.unitIndex = 1, .fallenIndex = 0});
    battle_effects::advance(*game, frameMs);
    CHECK(effects().explosions.size() == 2);
}

TEST_CASE_METHOD(Effects, "Listen_Should_FlashInArmyTypeColour_If_ShieldHolds", "[battle_view][effects]")
{
    foe.key = 3502;
    game->events(battle_event::ShieldHeld{.unitIndex = 0});
    game->events(battle_event::ShieldHeld{.unitIndex = 1});
    REQUIRE(effects().shields.size() == 2);
    CHECK(((effects().shields.front().bank == 0) && (effects().shields.back().bank == 1)));
}

TEST_CASE_METHOD(Effects, "Advance_Should_ClearSmoke_If_DamagedUnitIsDestroyed", "[battle_view][effects]")
{
    game->events(battle_event::HullDamaged{.unitIndex = 1});
    REQUIRE(effects().active());
    target->flags |= unit_flag::destroyed;
    battle_effects::advance(*game, frameMs);
    CHECK_FALSE(effects().active());
}
