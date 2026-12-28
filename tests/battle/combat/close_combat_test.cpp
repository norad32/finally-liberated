#include "battle/combat/close_combat.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <variant>

namespace
{

struct CloseCombat : test_support::Skirmish
{
    CloseCombat()
    {
        target->position = {.x = 10, .y = 11};
        shooter->position.facing = board::standing(4);
        target->position.facing = board::standing(0);
        shooter->flags |= 1U;
        target->flags |= 1U;
        shooter->target = 1;
        shooter->movement = 4;
        battle->noSelection = true;

        timing->closeCombat.front().fill({.ms = {10}, .count = 1});
    }

    void fight()
    {
        startCloseCombat(*game, *shooter);
        shooter->recoilPending = target->recoilPending = false;
        advanceCloseCombat(*game, 1000);
    }
};

bool lost(const Unit & unit)
{
    return (unit.flags & unit_flag::destroyed) != 0U;
}

} // namespace

TEST_CASE_METHOD(CloseCombat, "StartCloseCombat_Should_RotateFirst_If_DefenderFacesAway", "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    startCloseCombat(*game, *shooter);
    CHECK(battle->activity.is(BattleActivity::FacingEnemy));
}

TEST_CASE_METHOD(CloseCombat, "StartCloseCombat_Should_GiveUp_If_TargetIsGone", "[battle][close-combat]")
{
    target->flags |= unit_flag::destroyed;
    startCloseCombat(*game, *shooter);
    CHECK(battle->activity.idle());
}

TEST_CASE_METHOD(CloseCombat, "StartCloseCombat_Should_SpendMovement", "[battle][close-combat]")
{
    startCloseCombat(*game, *shooter);
    CHECK(shooter->movement == 0);
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_DestroyDefender_If_AttackerIsFarStronger", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    fight();
    CHECK((lost(*target) && !lost(*shooter)));
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_DestroyAttacker_If_DefenderIsFarStronger", "[battle][close-combat]")
{
    foe.closeAssaultFactor = 20;
    fight();
    CHECK((lost(*shooter) && !lost(*target)));
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_StrikeTwice_If_AnimationHasMark", "[battle][close-combat]")
{
    auto & times = timing->closeCombat.front();
    times.fill({.ms = {10, 10}, .count = 2, .marks = 2U});
    type.split = 1;
    type.count = 2;
    const Weapon blade{};
    type.weapon.at(1) = &blade;
    recordEvents();
    startCloseCombat(*game, *shooter);
    shooter->recoilPending = target->recoilPending = false;
    const battle_event::CloseCombatStrike strike{.unitIndex = 0, .weapon = &blade};

    advanceCloseCombat(*game, 5);
    CHECK(std::ranges::count(events, Event{strike}) == 0);
    advanceCloseCombat(*game, 5);
    CHECK(std::ranges::count(events, Event{strike}) == 1);

    for (int step = 0; step < 6; step++)
    {
        advanceCloseCombat(*game, 5);
    }

    CHECK(std::ranges::count(events, Event{strike}) == 2);
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_StayQuiet_If_AnimationHasNoMark", "[battle][close-combat]")
{
    recordEvents();
    fight();
    CHECK(std::ranges::none_of(
        events, [](const Event & event) { return std::holds_alternative<battle_event::CloseCombatStrike>(event); }));
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_CountEngagements", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    fight();
    CHECK(shooter->engagements == 1);
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_WaitForAttack", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    startCloseCombat(*game, *shooter);
    advanceCloseCombat(*game, 1000);
    CHECK_FALSE(lost(*target));
}
