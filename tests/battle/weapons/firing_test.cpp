#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deflector_shield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace
{

struct Firing : test_support::TwoUnits
{
    Firing()
    {
        session->cursor = 0;
        shooter->target = 1;
        shooter->movementPoints = 6;
        shooter->position.facing = board::standing(4);
        type.halfMovementRate = 4;
        foe.armour.front() = {10, 10, 10, 10, 10};
    }

    void fire() { REQUIRE(submit(*game, battle_order::Fire{.bank = battle->bank})); }

    void typeCode(std::string_view code)
    {
        for (const char key : code)
        {
            battleInput(game.get(), {.type = EventType::Key, .key = key, .controlHeld = true});
        }
    }

    void secondGun(const Weapon & weapon)
    {
        type.count = 2;
        type.weaponsInSlot.at(1) = 1;
        type.baseHitChance.at(1) = 80;
        type.weapon.at(1) = &weapon;
    }

    void offerSnapFire(int unitIndex = 1)
    {
        session->selected = unitIndex;
        battle->activity.pause(1);
        StepView view;
        REQUIRE(stepBattle(*game, 1, view));
    }
};

} // namespace

TEST_CASE_METHOD(Firing, "Fire_Should_LaunchOneShotPerWeapon", "[battle][firing]")
{
    fire();
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "BattleInput_Should_IgnoreOrdinaryShortcuts_If_TypingACode", "[battle][input]")
{
    game->screen = Screen::Battle;
    typeCode("cleansingfirx");
    CHECK(game->screen == Screen::Battle);
    CHECK(shooter->shotsRemaining == 1);
    CHECK(shooter->target == 1);
}

TEST_CASE_METHOD(Firing, "BattleInput_Should_RevealEnemiesBeyondCover_If_EyeOfTerrorIsOn", "[battle][input]")
{
    Tile * ridge = mapTile(session->map, 10, 12);
    REQUIRE(ridge);
    ridge->feature = 0x40;
    REQUIRE_FALSE(hasLineOfSight(session->map, *shooter, *target));
    target->flags &= ~1U;
    typeCode("eyeofterror");
    CHECK(hasLineOfSight(0, *target));
}

TEST_CASE_METHOD(Firing, "BattleInput_Should_RespectCoverAgain_If_EyeOfTerrorIsRepeated", "[battle][input]")
{
    Tile * ridge = mapTile(session->map, 10, 12);
    REQUIRE(ridge);
    ridge->feature = 0x40;
    typeCode("eyeofterroreyeofterror");
    clearLinesOfSight(*session, 2U);
    updateLinesOfSight(*session, *shooter);
    CHECK_FALSE(hasLineOfSight(0, *target));
}

TEST_CASE_METHOD(Firing, "Fire_Should_HitWithZeroBaseChance_If_CleansingFireIsOnForPlayerOne", "[battle][firing]")
{
    const bool repeat = GENERATE(false, true);
    game->random.counter = 1;
    type.baseHitChance.front() = 0;
    typeCode("cleansingfire");
    if (repeat)
    {
        typeCode("cleansingfire");
    }
    fire();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().hits == (repeat ? 0 : 1));
}

TEST_CASE_METHOD(Firing, "Fire_Should_StillCheckArmour_If_CleansingFireIsOn", "[battle][firing]")
{
    game->random.counter = 1;
    type.baseHitChance.front() = 0;
    foe.armour.front().fill(100);
    typeCode("cleansingfire");
    fire();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().result == combat::ImpactResult::Stopped);
}

TEST_CASE_METHOD(Firing, "Fire_Should_StopHitsOnPlayerOne_If_WhiteDwarfIsOn", "[battle][firing]")
{
    const bool repeat = GENERATE(false, true);
    shooter->armyIndex = session->currentPlayer = session->viewer = 1;
    session->armies.at(1).human = true;
    target->armyIndex = 0;
    type.baseHitChance.front() = 100;
    typeCode("whitedwarf");
    if (repeat)
    {
        typeCode("whitedwarf");
    }
    fire();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().result == (repeat ? combat::ImpactResult::Penetrated : combat::ImpactResult::Stopped));
}

TEST_CASE_METHOD(Firing, "Fire_Should_AimAtTheHeightOfTheArmourHit", "[battle][firing]")
{
    const int altitude = GENERATE(0, 16);
    target->altitude = altitude;
    type.baseHitChance.front() = 100;
    foe.armour.front().at(9) = 4;
    fire();
    REQUIRE(battle->shotCount == 1);
    REQUIRE(battle->shots.front().hits == 1);
    CHECK(battle->shots.front().flight.endHeight == 12 + altitude);
}

TEST_CASE_METHOD(Firing, "Fire_Should_SpendOneShotOnTheChosenGutbusterRound_If_ThereIsNoTertiaryBank", "[battle][firing]")
{
    Weapon explosion = gun;
    explosion.key = weapon_key::gutbusterExplosion;
    secondGun(gun);
    type.count = 3;
    type.lastBankStarts = {1, 0};
    type.weapon.at(2) = &explosion;
    type.weaponsInSlot.at(2) = 1;
    type.baseHitChance.at(2) = 100;
    shooter->shotsRemaining = 0x102;
    game->screen = Screen::Battle;
    recordEvents();
    const bool keyboard = GENERATE(false, true);
    if (keyboard)
    {
        battleInput(game.get(), {.type = EventType::Key, .key = '3'});
        battleInput(game.get(), {.type = EventType::Key, .key = '3'});
    }
    else
    {
        battleInput(game.get(), {.type = EventType::Down, .x = 528, .y = 222});
        battleInput(game.get(), {.type = EventType::Down, .x = 528, .y = 230});
    }

    fire();
    CHECK(std::ranges::count(events, Event{battle_event::ShotFired{.unitIndex = 0, .weapon = &explosion}}) == 1);
    CHECK(shooter->shotsRemaining == 2);
}

TEST_CASE_METHOD(Firing, "BattleInput_Should_PreviewTheSecondaryWeaponSilently_If_TheBankChanges", "[battle][feedback]")
{
    Weapon secondary = gun;
    secondary.sound = 2010;
    secondGun(secondary);
    type.split = 1;
    shooter->shotsRemaining = 0x11;
    game->screen = Screen::Battle;
    battleInput(game.get(), {.type = EventType::Down, .x = 528, .y = 222});
    REQUIRE(samples.size() == 1);
    CHECK(samples.front().key == 2010);
    CHECK(samples.front().volume == 0);
    CHECK(shooter->shotsRemaining == 0x11);
}

TEST_CASE_METHOD(Firing, "Fire_Should_ReportOneShot_If_UnitFiresTwoWeapons", "[battle][firing]")
{
    secondGun(gun);
    recordEvents();
    fire();
    REQUIRE(battle->shotCount == 2);
    CHECK(std::ranges::count(events, Event{battle_event::ShotFired{.unitIndex = 0, .weapon = &gun}}) == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_LimitOrdinaryGunsToFiveTilesAgainstStrikeCraft", "[battle][firing]")
{
    const int distance = GENERATE(4, 5, 6);
    CAPTURE(distance);
    foe.flags = unit_type_flag::strikeCraft;
    target->position.y = 10 + distance;
    CHECK(submit(*game, battle_order::Fire{}).has_value() == (distance <= 5));
    CHECK(battle->shotCount == (distance <= 5 ? 1 : 0));
}

TEST_CASE_METHOD(Firing, "Fire_Should_HalveTheDistanceToTheStrikeCraftAgainForEachAntiAirWeapon", "[battle][firing]")
{
    foe.flags = unit_type_flag::strikeCraft;
    target->position.y = 18;
    gun.flags = weapon_flag::antiAir;
    gun.range = 4;
    const Weapon second{.flags = weapon_flag::antiAir, .range = 2, .penetration = 50, .rateOfFire = 1};
    secondGun(second);
    fire();
    CHECK(battle->shotCount == 2);
}

TEST_CASE_METHOD(Firing, "Fire_Should_ShortenTheDistanceToStrikeCraftOnlyForLaterWeaponSlots", "[battle][firing]")
{
    const bool antiAirFirst = GENERATE(false, true);
    CAPTURE(antiAirFirst);
    foe.flags = unit_type_flag::strikeCraft;
    target->position.y = 18;
    Weapon second = gun;
    (antiAirFirst ? gun : second).flags = weapon_flag::antiAir;
    secondGun(second);
    fire();
    CHECK(battle->shotCount == (antiAirFirst ? 2 : 1));
}

TEST_CASE_METHOD(Firing, "Fire_Should_KeepFlyerMovementEvenWithAMoveOrFireWeapon", "[battle][firing]")
{
    shooter->flags |= unit_flag::flyer | unit_flag::moveOrFire;
    shooter->altitude = 32;
    fire();
    CHECK(shooter->movementPoints == 6);
}

TEST_CASE_METHOD(Firing, "Fire_Should_LeaveDetachedUnitsOutOfGroupFire", "[battle][firing]")
{
    gun.flags = weapon_flag::groupFire;
    Unit & mate = add(type, 0, {.x = 6, .y = 10});
    mate.shotsRemaining = 1;
    mate.detached = true;
    fire();
    CHECK(mate.shotsRemaining == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_SkipAnEmptyWeaponSlotAfterALoadedGun", "[battle][firing]")
{
    type.count = 2;
    type.weapons.at(1) = -2;
    fire();
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_RefuseAnInactiveTargetForAComputerGunner", "[battle][firing]")
{
    setOnlyHuman(*session, 1);
    target->flags |= unit_flag::embarked;
    CHECK_FALSE(submit(*game, battle_order::Fire{.target = 1}));
    CHECK(shooter->shotsRemaining == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_KeepTheWeaponBankLoaded_If_NoComputerWeaponCanReach", "[battle][firing]")
{
    setOnlyHuman(*session, 1);
    gun.range = 3;
    CHECK_FALSE(submit(*game, battle_order::Fire{.target = 1}));
    CHECK(shooter->shotsRemaining == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_NotSpendAShot_If_TheHumanIsNotTheViewer", "[battle][firing]")
{
    session->viewer = 1;
    CHECK_FALSE(submit(*game, battle_order::Fire{.target = 1}));
    CHECK(shooter->shotsRemaining == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_ClearADestroyedTargetEvenWithoutShotsRemaining", "[battle][firing]")
{
    shooter->shotsRemaining = 0;
    target->flags |= unit_flag::destroyed;
    CHECK_FALSE(submit(*game, battle_order::Fire{.target = 1}));
    CHECK(shooter->target == -1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_RefuseAnEmptyWeaponBankWithoutATarget", "[battle][firing]")
{
    shooter->shotsRemaining = 0;
    shooter->target = -1;
    CHECK_FALSE(submit(*game, battle_order::Fire{}));
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Firing, "Fire_Should_KeepAMissedShotInFlightDuringAComputerVolley", "[battle][firing]")
{
    setOnlyHuman(*session, 1);
    battle->activity.awaitImpact();
    battle->shots.front().weapon = &gun;
    battle->shots.front().flight.remaining = 50;
    battle->shotCount = 1;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 2);
    CHECK(battle->shots.front().flight.remaining == 50);
}

TEST_CASE_METHOD(Firing, "Fire_Should_KeepAWideVehicleFacingItsVictim", "[battle][firing]")
{
    const bool computer = GENERATE(false, true);
    const int facing = GENERATE(2, 4);
    CAPTURE(computer, facing);
    type.flags = unit_type_flag::vehicle | unit_type_flag::wide;
    shooter->position.facing = board::standing(facing);
    if (computer)
    {
        session->viewer = 1;
        setOnlyHuman(*session, 1);
    }
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    for (int i = 0; (i < 2) && battle->activity.is(BattleActivity::RotatingToFire); i++)
    {
        REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    }
    CHECK(board::facing(shooter->position.facing) == 4);
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_PreferTheEntrenchedRecoil_If_Available", "[battle][firing]")
{
    const bool available = GENERATE(false, true);
    CAPTURE(available);
    shooter->entrenched = true;
    timing->recoil.front().fill({.ms = {60}, .count = 1});
    if (available)
    {
        timing->entrenchedRecoil.front().fill({.ms = {20, 30}, .count = 2});
    }
    fire();
    CHECK(shooter->recoilTime == (available ? 50 : 60));
}

TEST_CASE_METHOD(Firing, "Fire_Should_AddTheSquadLeaderDelayToEverySquadRecoilFrame", "[battle][firing]")
{
    type.flags = unit_type_flag::infantry;
    shooter->flags |= unit_flag::squad;
    shooter->squadMemberDelays = {1, 1, 1, 1, 7};
    timing->recoil.front().fill({.ms = {20, 30}, .count = 2});
    fire();
    CHECK(shooter->recoilTime == 64);
}

TEST_CASE_METHOD(Firing, "Fire_Should_SkipZeroDurationRecoil", "[battle][firing]")
{
    timing->recoil.front().fill({.ms = {0}, .count = 1});
    fire();
    CHECK(shooter->recoil == 0);
}

TEST_CASE_METHOD(Firing, "Fire_Should_SkipRecoilForTheTertiaryWeaponBank", "[battle][firing]")
{
    secondGun(gun);
    type.lastBankStarts.at(1) = 1;
    shooter->shotsRemaining = weapon_bank::cost(weapon_bank::tertiary);
    battle->bank = weapon_bank::tertiary;
    fire();
    REQUIRE(battle->shotCount == 1);
    CHECK(shooter->recoil == 0);
}

TEST_CASE_METHOD(Firing, "Fire_Should_ReportMissingTarget_If_NoEnemyIsInRange", "[battle][firing]")
{
    gun.range = 2;
    recordEvents();
    REQUIRE_FALSE(submit(*game, battle_order::Fire{}));
    CHECK(events == std::vector<Event>{battle_event::ActionTraced{.site = "battle_dispatch:2", .unitIndex = 0},
                                       battle_event::TargetMissing{}});
}

TEST_CASE_METHOD(Firing, "Fire_Should_SpendTheWeapon", "[battle][firing]")
{
    fire();
    CHECK(shooter->shotsRemaining == 0);
}

TEST_CASE_METHOD(Firing, "Fire_Should_KeepMovement_If_UnitMayMoveAndFire", "[battle][firing]")
{
    fire();
    CHECK(shooter->movementPoints == 6);
}

TEST_CASE_METHOD(Firing, "Fire_Should_EndMovement_If_UnitMovesOrFires", "[battle][firing]")
{
    shooter->flags |= 0x10000U;
    fire();
    CHECK(shooter->movementPoints == 0);
}

TEST_CASE_METHOD(Firing, "Fire_Should_CostMovement_If_UnitFiresAndMoves", "[battle][firing]")
{
    shooter->flags |= 0x20000U;
    fire();
    CHECK(shooter->movementPoints == 2);
}

TEST_CASE_METHOD(Firing, "Fire_Should_DoNothing_If_NoEnemyIsInRange", "[battle][firing]")
{
    gun.range = 2;
    REQUIRE_FALSE(submit(*game, battle_order::Fire{}));
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Firing, "Fire_Should_WaitForRotation_If_VehicleFacesAway", "[battle][firing]")
{
    shooter->position.facing = board::standing(0);
    fire();
    CHECK((battle->rotationPending && (battle->shotCount == 0)));
}

TEST_CASE_METHOD(Firing, "Fire_Should_SpendWholeDetachment_If_WeaponNeedsGroupFire", "[battle][firing]")
{
    gun.flags = 0x40U;
    Unit & mate = add(type, 0, {.x = 6, .y = 10});
    mate.shotsRemaining = 1;
    fire();
    CHECK(mate.shotsRemaining == 0);
}

TEST_CASE_METHOD(Firing, "FireAtLocation_Should_LaunchBarrageAtTile", "[battle][firing]")
{
    gun.flags = 0x20000000U;
    REQUIRE(submit(*game, battle_order::FireAtLocation{.tile = {.x = 10, .y = 14}}));
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "FireAtLocation_Should_WaitForItsImpact_If_EarlierImpactWasForgotten", "[battle][firing]")
{
    gun.flags = 0x20000000U;
    battle->impactForgotten = true;
    REQUIRE(submit(*game, battle_order::FireAtLocation{.tile = {.x = 10, .y = 14}}));
    CHECK_FALSE(battle->impactForgotten);
}

TEST_CASE_METHOD(Firing, "FireAtLocation_Should_DoNothing_If_WeaponNeedsLineOfSight", "[battle][firing]")
{
    REQUIRE_FALSE(submit(*game, battle_order::FireAtLocation{.tile = {.x = 10, .y = 14}}));
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_ReactToEnemyThatActed", "[battle][firing]")
{
    target->flags |= unit_flag::acted;
    shooter->snapFireShots = 1;
    offerSnapFire();
    CHECK(shooter->snapFireShots == 0);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_KeepAWideVehiclesOriginalFootprintDuringSnapFire", "[battle][firing]")
{
    const int row = GENERATE(9, 11);
    const int facing = GENERATE(0, 4);
    const int column = GENERATE(0, 10);
    CAPTURE(row, facing, column);
    session->zoom = 2;
    session->search.routeCosts.allocate(size_t{size} * size);
    REQUIRE(session->search.routeCosts);
    type.flags = unit_type_flag::vehicle | unit_type_flag::wide;
    type.footprintByFacing.front() = 0x41;
    type.footprintByFacing.at(4) = 0x10;
    type.combinedFootprint = 0x51;
    shooter->position.x = target->position.x = column;
    shooter->position.facing = board::standing(facing);
    shooter->snapFireShots = 1;
    target->flags |= unit_flag::acted;
    offerSnapFire();
    REQUIRE(battle->shotCount == 1);
    REQUIRE(board::facing(shooter->position.facing) == 4);
    const UnitType squad{.flags = unit_type_flag::infantry};
    Unit & scout = add(squad, 0, {.x = column + 2, .y = row});
    scout.movementPoints = 2;
    session->selected = session->unitIndex(scout);
    const int occupiedRow = facing == 0 ? 9 : 11;
    CHECK(withinMovement(*session, column, row) == (row != occupiedRow));
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_ChooseTheHigherWeaponBank_If_SnapFireScoresTie", "[battle][firing]")
{
    secondGun(gun);
    type.split = 1;
    shooter->shotsRemaining = shooter->snapFireShots = 0x11;
    target->flags |= unit_flag::acted;
    offerSnapFire();
    REQUIRE(battle->shotCount == 1);
    CHECK(shooter->snapFireShots == 1);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_LeaveTheIntermediateFacingClearAfterTwoSnapFireRotations", "[battle][firing]")
{
    session->zoom = 2;
    session->search.routeCosts.allocate(size_t{size} * size);
    REQUIRE(session->search.routeCosts);
    type.flags = unit_type_flag::vehicle | unit_type_flag::wide;
    type.footprintByFacing.front() = 1;
    type.footprintByFacing.at(4) = 0x10;
    type.footprintByFacing.at(2) = 4;
    type.combinedFootprint = 0x15;
    secondGun(gun);
    type.split = 1;
    shooter->shotsRemaining = shooter->snapFireShots = 0x11;
    shooter->position.facing = board::standing(0);
    target->flags |= unit_flag::acted;
    offerSnapFire();
    REQUIRE(board::facing(shooter->position.facing) == 4);
    offerSnapFire();
    Unit & second = add(foe, 1, {.x = 16, .y = 10});
    second.flags |= unit_flag::acted;
    offerSnapFire(session->unitIndex(second));
    REQUIRE(board::facing(shooter->position.facing) == 2);
    const UnitType squad{.flags = unit_type_flag::infantry};
    Unit & scout = add(squad, 0, {.x = 8, .y = 11});
    scout.movementPoints = 2;
    session->selected = session->unitIndex(scout);
    CHECK(withinMovement(*session, 10, 11));
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_KeepSnapFireInReserveBehindARidge", "[battle][firing]")
{
    Tile * ridge = mapTile(session->map, 10, 12);
    REQUIRE(ridge);
    ridge->feature = 0x40;
    target->flags |= unit_flag::acted;
    shooter->snapFireShots = 1;
    offerSnapFire();
    CHECK(shooter->snapFireShots == 1);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_IgnoreInactiveSnapFireGunners", "[battle][firing]")
{
    shooter->flags |= unit_flag::embarked;
    shooter->snapFireShots = 1;
    target->flags |= unit_flag::acted;
    offerSnapFire();
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_SkipAnEmptySnapFireWeaponSlot", "[battle][firing]")
{
    shooter->snapFireShots = 1;
    type.weapons.front() = -2;
    target->flags |= unit_flag::acted;
    offerSnapFire();
    CHECK(shooter->snapFireShots == 1);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_KeepSnapFireForATargetWithinRange", "[battle][firing]")
{
    const int range = GENERATE(3, 4, 5);
    CAPTURE(range);
    gun.range = static_cast<uint8_t>(range);
    target->flags |= unit_flag::acted;
    shooter->snapFireShots = 1;
    offerSnapFire();
    CHECK(shooter->snapFireShots == (range < 4 ? 1 : 0));
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_KeepSnapFire_If_TheChosenWeaponSlotIsDisabled", "[battle][firing]")
{
    shooter->flags |= unit_flag::multipleHits;
    shooter->disabledWeaponSlotsAndDrive = 1;
    shooter->snapFireShots = 1;
    target->flags |= unit_flag::acted;
    offerSnapFire();
    CHECK(shooter->snapFireShots == 1);
    CHECK(battle->shotCount == 0);
}
TEST_CASE_METHOD(Firing, "StepBattle_Should_StaySilent_If_EnemyDidNothing", "[battle][firing]")
{
    shooter->snapFireShots = 1;
    offerSnapFire();
    CHECK(shooter->snapFireShots == 1);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_IgnoreInactiveOrRoutedTargetsForSnapFire", "[battle][firing]")
{
    const auto flag = GENERATE(unit_flag::embarked, unit_flag::destroyed, unit_flag::routed);
    CAPTURE(flag);
    target->flags |= unit_flag::acted | flag;
    shooter->snapFireShots = 1;
    offerSnapFire();
    CHECK(shooter->snapFireShots == 1);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_SpareOneShotWeaponsDuringSnapFire", "[battle][firing]")
{
    target->flags |= unit_flag::acted;
    shooter->snapFireShots = weapon_bank::cost(weapon_bank::oneShot);
    offerSnapFire();
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_LimitBarrageSnapFireToTheLowestAltitudes", "[battle][firing]")
{
    const int altitude = GENERATE(0, 1, 2);
    CAPTURE(altitude);
    target->flags |= unit_flag::acted | unit_flag::flyer;
    target->altitude = altitude;
    gun.flags = weapon_flag::indirectClass;
    shooter->snapFireShots = 1;
    offerSnapFire();
    CHECK(shooter->snapFireShots == (altitude == 2 ? 1 : 0));
}

TEST_CASE_METHOD(Firing, "StepBattle_Should_ReserveSpecialWeaponsForTargetsAtGroundLevel", "[battle][firing]")
{
    const int altitude = GENERATE(0, 1, board::elevationStep);
    CAPTURE(altitude);
    target->flags |= unit_flag::acted | unit_flag::flyer;
    target->altitude = altitude;
    gun.flags = weapon_flag::specialClass | 4U;
    shooter->snapFireShots = 1;
    offerSnapFire();
    CHECK(shooter->snapFireShots == (altitude == 0 ? 0 : 1));
}

TEST_CASE_METHOD(Firing, "ReleaseMisses_Should_KeepOnlyShotsThatHit", "[battle][firing]")
{
    battle->shotCount = 2;
    battle->shots.front().weapon = battle->shots.at(1).weapon = &gun;
    battle->shots.at(1).land(combat::ImpactResult::Penetrated);
    releaseMisses(*battle);
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "ReleaseMisses_Should_KeepMissesFlying", "[battle][firing]")
{
    battle->shotCount = 2;
    battle->shots.front().weapon = battle->shots.at(1).weapon = &gun;
    battle->shots.at(1).land(combat::ImpactResult::Penetrated);
    releaseMisses(*battle);
    CHECK(battle->trailCount == 1);
}

namespace
{

// Two squad members have two shots each. Every shot hits and penetrates.
struct SquadFire : Firing
{
    int hitsBy(uint32_t unitClass)
    {
        type.flags = unitClass;
        type.weaponsInSlot.front() = 4;
        type.baseHitChance.front() = 120;
        gun.penetration = 100;
        foe.flags = unit_type_flag::infantry;
        shooter->flags |= unit_flag::squad;
        shooter->squadMemberDelays = {1, 0, 0, 0, 1};
        target->flags |= unit_flag::squad;
        target->squadMemberDelays.fill(1);
        fire();
        REQUIRE(battle->shotCount == 1);
        return battle->shots.front().hits;
    }
};

} // namespace

TEST_CASE_METHOD(SquadFire, "Fire_Should_FireOneShotPerSquadMember_If_SquadIsInfantry", "[battle][firing]")
{
    CHECK(hitsBy(unit_type_flag::infantry) == 2);
}

TEST_CASE_METHOD(SquadFire, "Fire_Should_AddTheHeightOfEachHit_If_TwoShotsPenetrate", "[battle][firing]")
{
    foe.armour.front().at(9) = 6;
    REQUIRE(hitsBy(unit_type_flag::infantry) == 2);
    CHECK(battle->shots.front().flight.endHeight == 20);
}

TEST_CASE_METHOD(SquadFire, "Fire_Should_FireEveryShot_If_SquadRidesBikes", "[battle][firing]")
{
    CHECK(hitsBy(0x80U) == 4);
}

TEST_CASE_METHOD(SquadFire, "Fire_Should_FireEveryShot_If_SquadIsCavalry", "[battle][firing]")
{
    CHECK(hitsBy(0x30U) == 4);
}

namespace
{

struct MissileLaunch : Firing
{
    Projectile & launch(uint32_t kind)
    {
        constexpr uint32_t special = 0x80000000U;
        gun.flags = special | kind;
        fire();
        REQUIRE(battle->shotCount == 1);
        return battle->shots.front();
    }
};

} // namespace

TEST_CASE_METHOD(MissileLaunch, "Fire_Should_LaunchBarrageThatHopsSeveralTimes", "[battle][firing]")
{
    const Projectile & shot = launch(1);
    const int hops = std::get<BarrageShot>(shot.data).hops;
    CHECK(((hops >= 3) && (hops <= 6)));
}

TEST_CASE_METHOD(MissileLaunch, "Fire_Should_LaunchWarpMissileAtTarget", "[battle][firing]")
{
    const Projectile & shot = launch(2);
    CHECK(((std::get<WarpShot>(shot.data).damage >= 3) && (shot.target == 1)));
}

TEST_CASE_METHOD(MissileLaunch, "Fire_Should_LaunchVortexMissile", "[battle][firing]")
{
    CHECK(launch(4).flight.endHeight == board::elevationStep);
}

TEST_CASE_METHOD(MissileLaunch, "Fire_Should_FollowMissileToItsTarget", "[battle][firing]")
{
    launch(2);
    CHECK(battle->activity.is(BattleActivity::FollowingShotToTile));
}

TEST_CASE_METHOD(Firing, "Fire_Should_SkipDisabledWeapon", "[battle][firing]")
{
    type.count = 2;
    type.weapon.at(1) = &gun;
    type.weaponsInSlot.at(1) = 1;
    shooter->disabledWeaponSlotsAndDrive = 1;
    fire();
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "Fire_Should_UseUpMissileLauncher_If_WarlordFiresIt", "[battle][firing]")
{
    type.key = 1504;
    type.flags = 0x70U;
    type.count = 4;
    type.lastBankStarts.front() = 3;
    shooter->weaponSlots.at(3) = &gun;
    shooter->flags |= unit_flag::titan;
    shooter->shotsRemaining = weapon_bank::cost(weapon_bank::oneShot);
    battle->bank = weapon_bank::oneShot;
    shooter->art = target->art = nullptr;
    timing->recoil.at(weapon_bank::oneShot).fill({.ms = {10}, .count = 1});
    // A zero-length idle pose would never advance.
    shooter->squadMemberDelays.fill(1);
    target->squadMemberDelays.fill(1);
    fire();
    game->screen = Screen::Battle;
    battle->speed = 1;
    game->timers.schedule(battle->animation, battle, 10, 0);
    REQUIRE((shooter->disabledWeaponSlotsAndDrive & binary::bit(3)) == 0U);

    for (uint32_t now = 10; now <= 40; now += 10)
    {
        pollGame(game.get(), now);
    }

    CHECK((shooter->disabledWeaponSlotsAndDrive & binary::bit(3)) != 0U);
}

TEST_CASE_METHOD(Firing, "Fire_Should_WaitForNextUnit_If_KustomKannonDestroysItself", "[battle][firing]")
{
    gun.flags = weapon_flag::effectClass | weapon_flag::kustomKannon;
    fire();
    REQUIRE(shooter->isDestroyed());
    CHECK(battle->activity.is(BattleActivity::UnitDone));
}

TEST_CASE_METHOD(Firing, "Fire_Should_FollowTarget_If_DeflectingDragsterIsRightBesideIt", "[battle][firing]")
{
    const UnitType dragster{.key = unit_key::dragster, .count = 0};
    add(dragster, 1, {.x = 10, .y = 15});
    gun.flags = weapon_flag::indirectClass;
    battle->deflectorShields = true;
    rebuildDeflectorShields(*session);
    game->random.counter = 1;
    fire();
    REQUIRE(battle->shotCount == 1);
    const auto & shot = battle->shots.front();
    REQUIRE(shot.redirected);
    REQUIRE(shot.tile.x == 10);
    REQUIRE(shot.tile.y == 14);
    CHECK(shot.target == 1);
}
