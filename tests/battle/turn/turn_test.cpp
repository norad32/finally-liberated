#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>

namespace
{

struct Turn
{
    std::unique_ptr<Battlefield> field = std::make_unique<Battlefield>();
    BattleGame game{.battlefield = *field};
    UnitType type{.cost = 500, .flags = 0x70U, .halfMovementRate = 5, .hits = 10};
    Unit * unit = &field->units.front();

    Turn()
    {
        field->battle = std::make_unique<Battle>();
        field->turn = 2;
        field->count = 1;
        unit->unitType = &type;
        unit->flags = unit_flag::titan | unit_flag::multipleHits;
        unit->shields = 4;
        unit->id = UnitId{1};
    }

    std::optional<bool> reviewCursor()
    {
        field->review = 1;
        game.events.add(
            [this](const Event & event)
            {
                if (const auto * request = std::get_if<battle_event::ReviewCursorRequested>(&event))
                {
                    cursor = request->blocked;
                }
            });
        finishTurn(game);
        return cursor;
    }

    std::optional<bool> cursor;
};

struct Depleted : Turn
{
    Weapon gun{};
    DetachmentCard card{.cost = 200, .count = 1, .unitTypes = {&type}};
    Army * army = &field->armies.front();

    Depleted()
    {
        field->armyCount = 1;
        army->cards.front() = &card;
        army->baseline.front() = 200;
        type.halfMovementRate = 50;
        type.count = 4;
        type.split = 1;
        type.lastBankStarts = {2, 3};
        type.weapon.fill(&gun);
        unit->weaponSlots.fill(&gun);
    }
};

} // namespace

TEST_CASE_METHOD(Depleted, "FinishTurn_Should_ApplyTheMovementPenaltyAfterRecovery", "[battle][turn]")
{
    struct Example
    {
        int16_t beforeRecovery;
        int movement;
    };
    // A regular detachment recovers 40. At 26% the penalty still rounds down to zero.
    const auto example = GENERATE(Example{88, 100},
                                  Example{90, 100},
                                  Example{92, 100},
                                  Example{94, 99},
                                  Example{96, 98},
                                  Example{238, 51},
                                  Example{240, 50},
                                  Example{242, 50},
                                  Example{260, 50});
    CAPTURE(example.beforeRecovery);
    army->losses.front() = example.beforeRecovery;
    finishTurn(game);
    CHECK(unit->movementPoints == example.movement);
}

TEST_CASE_METHOD(Depleted, "FinishTurn_Should_RemoveOnlyTheSecondShotFromEachWeaponBankAfterHeavyLosses", "[battle][turn]")
{
    const auto losses = GENERATE(int16_t{92}, int16_t{94});
    CAPTURE(losses);
    army->losses.front() = losses;
    finishTurn(game);
    CHECK(unit->shotsRemaining == (losses == 92 ? 0x2122 : 0x1111));
}

TEST_CASE_METHOD(Depleted, "FinishTurn_Should_NotReduceAnAlreadySingleShotBarrage", "[battle][turn]")
{
    gun.flags = weapon_flag::indirectClass;
    army->losses.front() = 100;
    finishTurn(game);
    CHECK(unit->shotsRemaining == 0x1111);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_TestTheKustomForceFieldBeforeIncrementingTheTurn", "[battle][turn]")
{
    type.shieldType = shield_type::kustomForceField;
    struct Roll
    {
        uint32_t counter;
        int total;
        int down;
    };
    const auto roll = GENERATE(Roll{2, 9, 0}, Roll{21, 10, 4}, Roll{54, 11, 4});
    CAPTURE(roll.total);
    game.random.counter = roll.counter;
    finishTurn(game);
    CHECK(unit->shieldsDown == roll.down);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_KeepTheKustomForceFieldOnASuccessfulCheck", "[battle][turn]")
{
    type.shieldType = shield_type::kustomForceField;
    game.random.counter = 7;
    unit->shieldsDown = 1;
    finishTurn(game);
    CHECK(unit->shieldsDown == 1);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_ReplaceEarlierDamage_If_TheKustomForceFieldOverheats", "[battle][turn]")
{
    type.shieldType = shield_type::kustomForceField;
    unit->hitsTaken = 5;
    game.random.counter = 16;
    finishTurn(game);
    REQUIRE(unit->shieldsDown == 4);
    CHECK(unit->hitsTaken == 3);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_SkipAnAlreadyCollapsedKustomForceField", "[battle][turn]")
{
    type.shieldType = shield_type::kustomForceField;
    unit->shieldsDown = 4;
    game.random.counter = 16;
    finishTurn(game);
    CHECK(unit->hitsTaken == 0);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_TryEachDepletedVoidShieldEvenAfterARepair", "[battle][turn]")
{
    type.shieldType = shield_type::voidShield;
    unit->shieldsDown = 3;
    game.random.counter = 11;
    finishTurn(game);
    CHECK(unit->shieldsDown == 0);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_LeaveVoidShieldsDownAfterAFailedRepair", "[battle][turn]")
{
    type.shieldType = shield_type::voidShield;
    unit->shieldsDown = 1;
    game.random.counter = 1;
    finishTurn(game);
    CHECK(unit->shieldsDown == 1);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_RestoreFullMovementAfterARepair", "[battle][turn]")
{
    const auto damage = GENERATE(drive_flag::damaged, drive_flag::destroyed);
    CAPTURE(damage);
    unit->disabledWeaponSlotsAndDrive = damage;
    finishTurn(game);
    CHECK(unit->movementPoints == 10);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_KeepDriveDamageAfterAFailedRepair", "[battle][turn]")
{
    const auto damage = GENERATE(drive_flag::damaged, drive_flag::destroyed);
    CAPTURE(damage);
    unit->disabledWeaponSlotsAndDrive = damage;
    game.random.counter = 1;
    finishTurn(game);
    CHECK(unit->movementPoints == (damage == drive_flag::damaged ? 5 : 0));
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_NotRepairPermanentDriveDamage", "[battle][turn]")
{
    unit->markedWeaponSlotsAndDrive = drive_flag::destroyed;
    unit->disabledWeaponSlotsAndDrive = drive_flag::destroyed;
    finishTurn(game);
    CHECK(unit->movementPoints == 0);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_LeaveDisabledWeaponsAloneWhileRepairingTheDrive", "[battle][turn]")
{
    unit->disabledWeaponSlotsAndDrive = drive_flag::damaged | 1U;
    finishTurn(game);
    CHECK(unit->disabledWeaponSlotsAndDrive == 1U);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_CompleteEntrenchment", "[battle][turn]")
{
    type.flags = unit_type_flag::infantry;
    unit->flags = unit_flag::squad;
    unit->entrenching = true;
    finishTurn(game);
    CHECK(unit->entrenched);
    CHECK_FALSE(unit->entrenching);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_RecordTheTransportAllowanceForItsPassengers", "[battle][turn]")
{
    type.flags = unit_type_flag::vehicle | unit_type_flag::transport;
    unit->flags = 0;
    field->count = 2;
    const UnitType infantry{.flags = unit_type_flag::infantry};
    auto & passenger = field->units.at(1);
    passenger.unitType = &infantry;
    passenger.flags = unit_flag::embarked;
    passenger.transportId = unit->id;
    finishTurn(game);
    CHECK(passenger.initialTransportMovementPoints == 10);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_MoveRoutedUnitsBeforeHandover", "[battle][turn]")
{
    unit->flags |= unit_flag::routed;
    finishTurn(game);
    CHECK(field->battle->activity.is(BattleActivity::MovingRoutedUnits));
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_HandOverWithoutMovingRoutedPassengers", "[battle][turn]")
{
    unit->flags = unit_flag::routed | unit_flag::embarked;
    finishTurn(game);
    CHECK(field->battle->activity.is(BattleActivity::Handover));
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_ClearLossesForAnEmptyDetachment", "[battle][turn]")
{
    const DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&type}};
    auto & army = field->armies.front();
    army.cards.at(1) = &card;
    army.detachmentFlags.at(1) = detachment_flag::empty;
    army.losses.at(1) = 70;
    finishTurn(game);
    CHECK(army.losses.at(1) == 0);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_PreserveTheSelectedUnitsRemainingOrdersForReview", "[battle][turn]")
{
    field->review = 1;
    unit->movementPoints = 3;
    unit->shotsRemaining = 2;
    finishTurn(game);
    CHECK(field->battle->reviewMovementPoints == 3);
    CHECK(field->battle->reviewShotsRemaining == 2);
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_BlockTheReviewCursorOverThePlayersUnit", "[battle][turn]")
{
    const int army = GENERATE(0, 1);
    CAPTURE(army);
    unit->armyIndex = army;
    CHECK(reviewCursor() == std::optional{army == 0});
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_BlockTheReviewCursor_If_TheRestoredOpponentHasNoMorale", "[battle][turn]")
{
    const int morale = GENERATE(0, 1);
    CAPTURE(morale);
    field->restored = true;
    field->armies.at(1).moraleScore = morale;
    unit->armyIndex = 1;
    CHECK(reviewCursor() == std::optional{morale == 0});
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_BlockTheReviewCursorWithoutASelection", "[battle][turn]")
{
    field->battle->noSelection = true;
    field->selected = -1;
    CHECK(reviewCursor() == std::optional{true});
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_OmitTheReviewCursorInHotseat", "[battle][turn]")
{
    field->armies.front().human = field->armies.at(1).human = true;
    CHECK_FALSE(reviewCursor().has_value());
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_ChooseTheFirstArmyWithOrdersInDetachmentMode", "[battle][turn]")
{
    const bool detached = GENERATE(false, true);
    CAPTURE(detached);
    game.playMode = 1;
    field->armyCount = 2;
    unit->armyIndex = 1;
    unit->detached = detached;
    finishTurn(game);
    CHECK(field->currentPlayer == (detached ? 0 : 1));
}

TEST_CASE_METHOD(Turn, "FinishTurn_Should_ArmAMovingBarrageOnlyOnceItStartsSettling", "[battle][turn]")
{
    const auto stage = GENERATE(MovingBarrageStage::Expiring, MovingBarrageStage::Settling, MovingBarrageStage::Dormant);
    CAPTURE(stage);
    field->battle->movingBarrageCount = 1;
    auto & barrage = field->battle->movingBarrages.front();
    barrage.stage = stage;
    finishTurn(game);
    CHECK(barrage.stage == (stage == MovingBarrageStage::Expiring ? stage : MovingBarrageStage::Armed));
}
