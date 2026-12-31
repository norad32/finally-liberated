#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <variant>

namespace
{

struct CloseCombat : test_support::TwoUnits
{
    CloseCombat()
    {
        target->position = {.x = 10, .y = 11};
        shooter->position.facing = board::standing(4);
        target->position.facing = board::standing(0);
        shooter->flags |= 1U;
        target->flags |= 1U;
        shooter->movementPoints = 4;

        timing->closeCombat.front().fill({.ms = {10}, .count = 1});
    }

    void charge() { REQUIRE(submit(*game, battle_order::Charge{.target = 1})); }

    void tick(int elapsed)
    {
        StepView view;
        REQUIRE(stepBattle(*game, elapsed, view));
    }

    void fight()
    {
        charge();
        REQUIRE(battle->activity.is(BattleActivity::CloseCombat));
        tick(10);
        tick(1000);
    }
};

bool lost(const Unit & unit)
{
    return (unit.flags & unit_flag::destroyed) != 0U;
}

} // namespace

TEST_CASE_METHOD(CloseCombat, "Charge_Should_RotateFirst_If_DefenderFacesAway", "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    charge();
    CHECK(battle->activity.is(BattleActivity::FacingEnemy));
}

TEST_CASE_METHOD(CloseCombat, "DispatchActivity_Should_GiveUp_If_TargetIsGone", "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    charge();
    REQUIRE(battle->activity.is(BattleActivity::FacingEnemy));
    target->flags |= unit_flag::destroyed;
    dispatchActivity(*game);
    CHECK(battle->activity.idle());
}

TEST_CASE_METHOD(CloseCombat,
                 "DispatchActivity_Should_CancelCloseCombat_If_TheTargetIsClearedDuringRotation",
                 "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    charge();
    REQUIRE(battle->activity.is(BattleActivity::FacingEnemy));
    shooter->target = -1;
    dispatchActivity(*game);
    CHECK(battle->activity.idle());
    CHECK(target->engagements == 0);
}

TEST_CASE_METHOD(CloseCombat, "Charge_Should_SpendMovement", "[battle][close-combat]")
{
    charge();
    CHECK(shooter->movementPoints == 0);
}

TEST_CASE_METHOD(CloseCombat, "Charge_Should_WaitForBothCombatantsToRotate", "[battle][close-combat]")
{
    shooter->position.facing = board::standing(0);
    target->position.facing = board::standing(4);
    charge();
    REQUIRE(battle->activity.is(BattleActivity::FacingEnemy));
    CHECK(board::facing(shooter->position.facing) != 0);
    CHECK(board::facing(target->position.facing) != 4);
}

TEST_CASE_METHOD(CloseCombat, "Charge_Should_LetAnImmobilisedDefenderFightWithoutRotating", "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    target->disabledWeaponSlotsAndDrive = drive_flag::destroyed;
    charge();
    REQUIRE(battle->activity.is(BattleActivity::CloseCombat));
    CHECK(board::facing(target->position.facing) == 4);
}

TEST_CASE_METHOD(CloseCombat, "Charge_Should_SkipRotationForAHiddenDefender", "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    target->flags = 0;
    charge();
    REQUIRE(battle->activity.is(BattleActivity::CloseCombat));
    CHECK(board::facing(target->position.facing) == 0);
}

TEST_CASE_METHOD(CloseCombat, "Charge_Should_WaitForAHiddenRoutedDefenderToRotate", "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    target->flags = unit_flag::routed;
    charge();
    CHECK(battle->activity.is(BattleActivity::FacingEnemy));
}

TEST_CASE_METHOD(CloseCombat,
                 "Charge_Should_KeepMovementPointsAfterWinningSpecialCloseCombatAgainstInfantry",
                 "[battle][close-combat]")
{
    const bool infantry = GENERATE(false, true);
    const auto counter = GENERATE(0U, 1U);
    CAPTURE(infantry, counter);
    type.flags |= unit_type_flag::closeCombatTrait;
    foe.flags = infantry ? unit_type_flag::infantry : unit_type_flag::vehicle;
    game->random.counter = counter;
    charge();
    REQUIRE(battle->activity.is(BattleActivity::CloseCombat));
    CHECK(shooter->movementPoints == (infantry && (counter == 1U) ? 4 : 0));
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_DestroyDefender_If_AttackerIsFarStronger", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    fight();
    CHECK((lost(*target) && !lost(*shooter)));
}

TEST_CASE_METHOD(CloseCombat,
                 "StepBattle_Should_NotRecordASecondLoss_If_TheDefenderDiesBeforeTheBlow",
                 "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    charge();
    REQUIRE(battle->activity.is(BattleActivity::CloseCombat));
    tick(10);
    target->flags |= unit_flag::destroyed;
    battle->lossCount = 1;
    battle->losses.front().tile = target->position;
    tick(1000);
    REQUIRE(shooter->engagements == 1);
    CHECK(battle->lossCount == 1);
    CHECK_FALSE(battle->losses.front().closeCombatBurst);
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_DestroyAttacker_If_DefenderIsFarStronger", "[battle][close-combat]")
{
    foe.closeAssaultFactor = 20;
    fight();
    CHECK((lost(*shooter) && !lost(*target)));
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_HitTwice_If_AnimationHasMark", "[battle][close-combat]")
{
    auto & times = timing->closeCombat.front();
    times.fill({.ms = {10, 10}, .count = 2, .marks = 2U});
    type.split = 1;
    type.count = 2;
    const Weapon blade{};
    type.weapon.at(1) = &blade;
    recordEvents();
    charge();
    tick(5);
    const battle_event::CloseCombatHit hit{.unitIndex = 0, .weapon = &blade};

    tick(5);
    CHECK(std::ranges::count(events, Event{hit}) == 0);
    tick(5);
    CHECK(std::ranges::count(events, Event{hit}) == 1);

    for (int step = 0; step < 6; step++)
    {
        tick(5);
    }

    CHECK(std::ranges::count(events, Event{hit}) == 2);
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_StayQuiet_If_AnimationHasNoMark", "[battle][close-combat]")
{
    recordEvents();
    fight();
    CHECK(std::ranges::none_of(
        events, [](const Event & event) { return std::holds_alternative<battle_event::CloseCombatHit>(event); }));
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_UseTheLastWeaponBank_If_TheSecondWeaponIsOptional", "[battle][close-combat]")
{
    const bool second = GENERATE(false, true);
    CAPTURE(second);
    const Weapon blade{};
    const Weapon claw{};
    type.count = 3;
    type.split = 1;
    type.lastBankStarts.at(1) = 2;
    type.weapon.at(1) = &blade;
    type.weapon.at(2) = &claw;
    if (second)
    {
        type.flags |= unit_type_flag::hitsWithSecondWeapon;
    }
    timing->closeCombat.front().fill({.ms = {10, 10}, .count = 2, .marks = 2U});
    recordEvents();
    fight();
    const battle_event::CloseCombatHit hit{.unitIndex = 0, .weapon = second ? &blade : &claw};
    CHECK(std::ranges::count(events, Event{hit}) == 2);
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_PlayTheEntrenchedDefendersOwnAttackMarks", "[battle][close-combat]")
{
    target->entrenched = true;
    foe.count = 1;
    foe.weapon.front() = &gun;
    timing->closeCombat.back().fill({.ms = {10, 10}, .count = 2, .marks = 2U});
    recordEvents();
    charge();
    tick(5);
    tick(10);
    CHECK(std::ranges::count(events, Event{battle_event::CloseCombatHit{.unitIndex = 1, .weapon = &gun}}) == 1);
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_CountOnlyTheDefenderAfterWinningSpecialCloseCombat", "[battle][close-combat]")
{
    type.flags |= unit_type_flag::closeCombatTrait;
    foe.flags = unit_type_flag::infantry;
    game->random.counter = 1;
    fight();
    REQUIRE(lost(*target));
    CHECK(shooter->engagements == 0);
    CHECK(target->engagements == 1);
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_CountEngagements", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    fight();
    CHECK(shooter->engagements == 1);
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_WaitForAttack", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    charge();
    tick(1000);
    CHECK_FALSE(lost(*target));
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_LeaveBothCombatantsStandingOnATie", "[battle][close-combat]")
{
    type.closeAssaultFactor = 2;
    fight();
    CHECK_FALSE(lost(*shooter));
    CHECK_FALSE(lost(*target));
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_ApplyTheExtraDamageDieToTheWinningMargin", "[battle][close-combat]")
{
    const bool extra = GENERATE(false, true);
    CAPTURE(extra);
    type.closeAssaultFactor = 5;
    gun.flags = extra ? 0x400U : 0U;
    foe.hits = 10;
    target->flags |= unit_flag::multipleHits;
    fight();
    CHECK(target->hitsTaken == (extra ? 6 : 3));
}

TEST_CASE_METHOD(CloseCombat, "StepBattle_Should_ResolveASecondCriticalHitAfterTheWinningMargin", "[battle][close-combat]")
{
    const int hull = GENERATE(4, 5);
    CAPTURE(hull);
    game->random.counter = 0;
    type.closeAssaultFactor = 5;
    gun.flags = 0x800U;
    foe.flags |= unit_type_flag::criticalTable;
    foe.hits = static_cast<uint8_t>(hull);
    foe.damage.fill(0);
    target->flags |= unit_flag::multipleHits;
    fight();
    CHECK(target->hitsTaken == 4);
    CHECK(lost(*target) == (hull == 4));
}
