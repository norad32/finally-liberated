#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>

namespace
{

// The AI moves the Orks. Its only gunner has the human's unit in range.
struct ComputerPhase : test_support::TwoUnits
{
    DetachmentCard cheap{.cost = 100, .count = 1, .unitTypes = {&foe}};
    DetachmentCard expensive{.cost = 200, .count = 1, .unitTypes = {&foe}};

    ComputerPhase()
    {
        session->flags = session_flag::quickBattle;
        session->currentPlayer = 1;
        session->search.routeCosts.allocate(size_t{size} * size);
        session->search.influence.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        REQUIRE(session->search.influence);
        battle->lastUnitIndex = -1;
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 100;
        session->armies.at(1).cards.front() = &expensive;
        type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
        foe.flags = unit_type_flag::vehicle;
        foe.count = 1;
        foe.weaponsInSlot.front() = 1;
        foe.baseHitChance.front() = 80;
        foe.weapon.front() = &gun;
        foe.halfMovementRate = 4;
        target->shotsRemaining = 1;
    }

    // The second detachment is cheaper than the first.
    Unit & addDetachment()
    {
        Unit & unit = add(foe, 1, {.x = 12, .y = 14});
        unit.detachment = 1;
        unit.shotsRemaining = 1;
        session->armies.at(1).cards.at(1) = &cheap;
        return unit;
    }

    [[nodiscard]] bool done(int detachment) const
    {
        return (session->armies.at(1).detachmentFlags.at(detachment) & detachment_flag::done) != 0U;
    }

    void decide() { REQUIRE(giveAiOrder(*game) == BattleActivityResult::Stop); }

    void hitDuringSearch(int delay)
    {
        battle->shotCount = 1;
        Projectile & shot = battle->shots.front();
        shot = {.weapon = &gun, .target = 1, .tile = target->position, .flight = {.remaining = delay, .sheet = -1}};
        shot.land(combat::ImpactResult::Penetrated);
        game->searchStep = [](BattleGame & searching) { advanceProjectiles(searching, 1); };
    }

    void commitDetachment()
    {
        game->playMode = 1;
        session->selected = 1;
        session->detachmentActivated = 1;
    }

    void coverTarget()
    {
        Tile * ridge = mapTile(session->map, 10, 12);
        REQUIRE(ridge);
        ridge->feature = 0x40;
    }

    void secondWeaponBank(const Weapon & weapon)
    {
        foe.count = 2;
        foe.split = 1;
        foe.weapon.at(1) = &weapon;
        foe.weaponsInSlot.at(1) = 1;
        foe.baseHitChance.at(1) = 80;
        target->shotsRemaining = 0x11;
    }
};

struct AirStrike : ComputerPhase
{
    AirStrike()
    {
        session->zoom = 2;
        session->scenario = 0x1100;
        foe.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft;
        target->flags = unit_flag::flyer | unit_flag::strikeCraft;
        target->movementPoints = 8;
        target->altitude = board::cruiseAltitude;
        target->route.goal = target->position;
        battle->airStrikeUnit = target;
        recordEvents();
    }
};

} // namespace

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_FireAtEnemyInRange", "[battle][ai]")
{
    decide();
    CHECK(battle->shotCount == 1);
    CHECK(target->target == 0);
    CHECK(target->shotsRemaining == 0);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_CancelTheAttack_If_TheUnitIsDestroyedWhileChoosingOrders", "[battle][ai]")
{
    const bool charge = GENERATE(false, true);
    CAPTURE(charge);
    add(foe, 1, {.x = 16, .y = 14});
    if (charge)
    {
        timing->closeCombat.front().fill({.ms = {10}, .count = 1});
        foe.closeAssaultFactor = 10;
        foe.baseHitChance.front() = 10;
        target->movementPoints = 8;
    }
    hitDuringSearch(2);
    decide();
    REQUIRE(target->isDestroyed());
    CHECK_FALSE(target->route.charging);
    CHECK(battle->shotCount == 0);
    CHECK(target->shotsRemaining == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_ChooseCheapestDetachment", "[battle][ai]")
{
    const Unit & second = addDetachment();
    decide();
    CHECK(session->selected == session->unitIndex(second));
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_ChooseMostExpensiveDetachment_If_InDetachmentMode", "[battle][ai]")
{
    game->playMode = 1;
    addDetachment();
    decide();
    CHECK(session->selected == session->unitIndex(*target));
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_FinishDetachment_If_ItCanDoNothing", "[battle][ai]")
{
    target->shotsRemaining = 0;
    decide();
    CHECK(done(0));
    CHECK(session->currentPlayer == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_EndPhase_If_EveryDetachmentIsFinished", "[battle][ai]")
{
    session->armies.at(1).detachmentFlags.front() = detachment_flag::done;
    decide();
    CHECK(session->currentPlayer == 0);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_ApproachEnemy_If_OutOfRange", "[battle][ai]")
{
    session->zoom = 2; // The whole map is in view, so the camera stays where it is.
    gun.range = 3;
    target->position = {.x = 10, .y = 18};
    target->movementPoints = 4;
    decide();
    const Position goal = target->route.goal;
    CHECK(battle->shotCount == 0);
    CHECK(staggeredDistance(goal.x, goal.y, shooter->position.x, shooter->position.y) < 8);
}

TEST_CASE_METHOD(ComputerPhase, "RecallAirStrike_Should_TakeFlyerOffTheMap", "[battle][ai]")
{
    battle->airStrikeUnit = target;
    REQUIRE(submit(*game, battle_order::RecallAirStrike{}));
    CHECK(battle->airStrikeUnit == nullptr);
    CHECK((target->flags & unit_flag::destroyed) != 0U);
    CHECK(target->position.y == -2);
    CHECK(session->viewOf(*target).returning.remaining > 0);
}

TEST_CASE_METHOD(ComputerPhase, "DispatchActivity_Should_LeaveTheBattleUnchangedUntilTheComputerDecides", "[battle][ai]")
{
    battle->bank = weapon_bank::oneShot;
    const uint64_t before = stateHash(*session, game->random);
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Decide);
    CHECK(target->target == -1);
    CHECK(battle->bank == weapon_bank::oneShot);
    CHECK(stateHash(*session, game->random) == before);
}

TEST_CASE_METHOD(ComputerPhase, "DispatchActivity_Should_NotStartAnotherOrderDuringTheSearch", "[battle][ai]")
{
    static int visits{};
    visits = 0;
    game->searchStep = [](BattleGame & searching)
    {
        visits++;
        REQUIRE(visits == 1);
        CHECK(dispatchActivity(searching) == BattleActivityResult::Continue);
    };
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Stop);
    CHECK(visits == 1);
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_MarkUnitDone_If_ItCanNeitherMoveNorReachAnEnemy", "[battle][ai]")
{
    session->units.front().flags |= unit_flag::destroyed;
    decide();
    CHECK((target->flags & unit_flag::done) != 0U);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_KeepTheFirstDetachment_If_CostsMatch", "[battle][ai]")
{
    game->playMode = GENERATE(0, 1);
    CAPTURE(game->playMode);
    cheap.cost = expensive.cost;
    addDetachment();
    decide();
    CHECK(session->selected == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_KeepTheActivatedDetachmentDespiteABetterAlternative", "[battle][ai]")
{
    cheap.cost = 300;
    const auto & other = addDetachment();
    commitDetachment();
    decide();
    CHECK(session->selected == 1);
    CHECK(other.shotsRemaining == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_SkipUnitsThatCannotAct", "[battle][ai]")
{
    const auto flag = GENERATE(unit_flag::done, unit_flag::embarked);
    CAPTURE(flag);
    target->flags |= flag;
    Unit & other = add(foe, 1, {.x = 12, .y = 14});
    other.shotsRemaining = 1;
    decide();
    CHECK(session->selected == session->unitIndex(other));
    CHECK(target->shotsRemaining == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_SelectTheFirstOfTwoEquallyGoodGunners", "[battle][ai]")
{
    Unit & other = add(foe, 1, {.x = 10, .y = 6});
    other.shotsRemaining = 1;
    decide();
    CHECK(session->selected == 1);
    CHECK(other.shotsRemaining == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_HoldOnlyAnUnchangedRepeatOrder", "[battle][ai]")
{
    const auto shots = GENERATE(1, 2);
    const auto movement = GENERATE(0, 1);
    CAPTURE(shots, movement);
    battle->lastUnitIndex = 1;
    battle->lastShotsRemaining = shots;
    battle->lastMovementPoints = movement;
    decide();
    const bool repeated = (shots == 1) && (movement == 0);
    CHECK(((target->flags & unit_flag::done) != 0U) == repeated);
    CHECK(battle->shotCount == (repeated ? 0 : 1));
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_HoldFire_If_TheVolleyWouldOverflow", "[battle][ai]")
{
    for (auto & shot : battle->shots)
    {
        shot.weapon = &gun;
        shot.land(combat::ImpactResult::Penetrated);
    }
    battle->shotCount = static_cast<int>(battle->shots.size());
    decide();
    CHECK((target->flags & unit_flag::done) != 0U);
    CHECK(target->shotsRemaining == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_WaitForASpotterBeforeFiringOverARidge", "[battle][ai]")
{
    const bool spotted = GENERATE(false, true);
    CAPTURE(spotted);
    coverTarget();
    gun.flags = weapon_flag::indirectClass;
    shooter->flags = spotted ? 2U : 0U;
    decide();
    CHECK(battle->shotCount == (spotted ? 1 : 0));
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_KeepTheFirstSpottedTarget_If_ASecondIsWorthLess", "[battle][ai]")
{
    coverTarget();
    gun.flags = weapon_flag::indirectClass;
    shooter->flags = 2U;
    UnitType light = type;
    light.cost = 10;
    add(light, 0, {.x = 10, .y = 9}).flags = 2U;
    decide();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().target == 0);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_UseTheSecondWeaponBank_If_TheFirstCannotReach", "[battle][ai]")
{
    const Weapon longGun{.range = 20, .penetration = 50, .rateOfFire = 1};
    gun.range = 3;
    secondWeaponBank(longGun);
    decide();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().weapon == &longGun);
    CHECK(target->shotsRemaining == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_UseASpottersTargetForTheLaterWeaponBankOnlyWithinRange", "[battle][ai]")
{
    const auto range = GENERATE(as<uint8_t>{}, 3, 4, 5);
    CAPTURE(range);
    const Weapon shell{.flags = weapon_flag::indirectClass, .range = range, .penetration = 50, .rateOfFire = 1};
    gun.range = 2;
    secondWeaponBank(shell);
    coverTarget();
    shooter->flags |= 2U;
    decide();
    CHECK(battle->shotCount == (range < 4 ? 0 : 1));
    CHECK(target->shotsRemaining == (range < 4 ? 0x11 : 1));
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_KeepTheFirstTarget_If_TheSecondWeaponBankHasLessRange", "[battle][ai]")
{
    const Weapon shortGun{.range = 3, .penetration = 50, .rateOfFire = 1};
    secondWeaponBank(shortGun);
    const UnitType cheapTarget{.cost = 10, .flags = unit_type_flag::vehicle};
    add(cheapTarget, 0, {.x = 10, .y = 16});
    decide();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().weapon == &gun);
    CHECK(battle->shots.front().target == 0);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_PreferTheFirstWeaponBank_If_BothCanReach", "[battle][ai]")
{
    const Weapon second{.range = 4, .penetration = 100, .rateOfFire = 1};
    secondWeaponBank(second);
    decide();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().weapon == &gun);
    CHECK(target->shotsRemaining == 0x10);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_FireInsteadOfChargingAnEnemyWithoutACloseCombatPose", "[battle][ai]")
{
    const bool loaded = GENERATE(false, true);
    CAPTURE(loaded);
    timing->closeCombat.front().fill({.ms = {10}, .count = 1});
    shooter->entrenched = loaded;
    if (!loaded)
    {
        shooter->art = nullptr;
        shooter->timing = nullptr;
    }
    foe.closeAssaultFactor = 10;
    foe.baseHitChance.front() = 10;
    target->movementPoints = 8;
    decide();
    CHECK(battle->shotCount == 1);
    CHECK_FALSE(target->route.charging);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_NotChooseADisabledOrMissingGun", "[battle][ai]")
{
    const bool disabled = GENERATE(false, true);
    CAPTURE(disabled);
    if (disabled)
    {
        target->flags |= unit_flag::multipleHits;
        target->disabledWeaponSlotsAndDrive = 1;
    }
    else
    {
        foe.weapon.front() = nullptr;
    }
    decide();
    CHECK(battle->shotCount == 0);
    CHECK(done(0));
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_PreferAWinningChargeToAnUnlikelyShot", "[battle][ai]")
{
    const auto passenger = GENERATE(unit_flag::embarked, unit_flag::destroyed);
    CAPTURE(passenger);
    add(type, 0, shooter->position).flags = passenger;
    timing->closeCombat.front().fill({.ms = {10}, .count = 1});
    foe.closeAssaultFactor = 10;
    foe.baseHitChance.front() = 10;
    target->movementPoints = 8;
    decide();
    CHECK(target->route.charging);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_FireInsteadOfChargingAcrossImpassableGround", "[battle][ai]")
{
    timing->closeCombat.front().fill({.ms = {10}, .count = 1});
    foe.closeAssaultFactor = 10;
    foe.baseHitChance.front() = 10;
    target->movementPoints = 8;
    for (int column = 0; column < size; column++)
    {
        Tile * tile = mapTile(session->map, column, 12);
        REQUIRE(tile);
        tile->terrain = board::impassableTerrain;
    }
    decide();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().target == 0);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_Entrench_If_InfantryCannotImproveItsPosition", "[battle][ai]")
{
    const int points = GENERATE(3, 4, 5);
    CAPTURE(points);
    foe.flags = unit_type_flag::infantry;
    target->shotsRemaining = 0;
    target->movementPoints = points;
    for (auto & tile : session->map.tiles.view())
    {
        tile.sealed = true;
    }
    Tile * here = mapTile(session->map, 10, 14);
    REQUIRE(here);
    here->sealed = false;
    decide();
    CHECK(target->entrenching == (points >= 4));
    CHECK(((target->flags & unit_flag::done) != 0U) == (points < 4));
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_EndThePhase_If_NoGroundUnitOrStrikeCraftCanAct", "[battle][ai]")
{
    commitDetachment();
    target->shotsRemaining = 0;
    decide();
    CHECK(session->currentPlayer == 0);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_ClearSelectionAtPlayerHandover_If_TheDetachmentIsDone", "[battle][ai]")
{
    commitDetachment();
    target->shotsRemaining = 0;
    decide();
    REQUIRE(battle->activity.is(BattleActivity::Handover));
    CHECK(battle->noSelection);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_RecallStrikeCraftBeforeGroundFire_If_ItHasNoShotsLeft", "[battle][ai]")
{
    const UnitType strikeCraftType{.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};
    auto & flyer = add(strikeCraftType, 1, {.x = 12, .y = 14});
    flyer.flags = unit_flag::flyer | unit_flag::strikeCraft;
    battle->airStrikeUnit = &flyer;
    decide();
    CHECK(flyer.isDestroyed());
    CHECK(target->shotsRemaining == 1);
}

TEST_CASE_METHOD(ComputerPhase, "GiveAiOrder_Should_ForgetADetachedFlyerAndContinueOnTheGround", "[battle][ai]")
{
    const UnitType strikeCraftType{.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};
    auto & flyer = add(strikeCraftType, 1, {.x = 12, .y = 14});
    flyer.detached = true;
    battle->airStrikeUnit = &flyer;
    decide();
    CHECK(battle->airStrikeUnit == nullptr);
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_LaunchAParkedStrikeCraftAndFireOnEntry", "[battle][ai]")
{
    target->position = {.x = 0, .y = -2};
    target->flags |= unit_flag::destroyed;
    battle->airStrikeUnit = nullptr;
    game->random.counter = 0;
    decide();
    REQUIRE(std::ranges::contains(events, Event{battle_event::FlyerLaunched{.unitIndex = 1}}));
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().source == 1);
    CHECK(battle->shots.front().target == 0);
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_RecallStrikeCraftWithoutAPenetrableTarget", "[battle][ai]")
{
    type.armour.front().fill(100);
    decide();
    CHECK(target->isDestroyed());
    CHECK(target->position.y == -2);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_FinishAnImmobileStrikeCraftWithoutAPenetrableTarget", "[battle][ai]")
{
    commitDetachment();
    target->movementPoints = 0;
    type.armour.front().fill(100);
    decide();
    CHECK((target->flags & unit_flag::done) != 0U);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_FlyIntoRangeBeforeFiring", "[battle][ai]")
{
    gun.range = 2;
    decide();
    REQUIRE(battle->airStrikeUnit == target);
    CHECK(staggeredDistance(target->route.goal, shooter->position) <= 2);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_PreferCoverToTheFirstOpenFiringPosition", "[battle][ai]")
{
    const int column = GENERATE(9, 11);
    const bool defended = GENERATE(false, true);
    CAPTURE(column, defended);
    session->armies.front().companies = 1;
    const Weapon defence{.range = 10, .rateOfFire = 1};
    type.weapon.front() = defended ? &defence : nullptr;
    type.cost = 10;
    gun.range = 2;
    Tile * cover = mapTile(session->map, column, 10);
    REQUIRE(cover);
    cover->flags = 6;
    decide();
    REQUIRE(battle->airStrikeUnit == target);
    CHECK(sameTile(target->route.goal, Position{column, 10}));
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_RecallStrikeCraftWithNoApproach", "[battle][ai]")
{
    gun.range = 2;
    for (int direction = 0; direction < board::directions; direction++)
    {
        const Position next = board::adjacent(target->position, direction);
        Tile * tile = mapTile(session->map, next.x, next.y);
        REQUIRE(tile);
        tile->feature = 0xf0;
    }
    decide();
    CHECK(battle->airStrikeUnit == nullptr);
    CHECK(target->position.y == -2);
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_EndTheAirStrike_If_TheFlyerIsShotDownDuringTheSearch", "[battle][ai]")
{
    gun.range = 2;
    std::ranges::for_each(timing->crash, [](auto & steps) { steps.fill({.ms = 10}); });
    hitDuringSearch(1);
    decide();
    REQUIRE(target->isDestroyed());
    CHECK(battle->airStrikeUnit == nullptr);
    CHECK(battle->activity.is(BattleActivity::FlyerCrashing));
}

TEST_CASE_METHOD(AirStrike, "GiveAiOrder_Should_UseTheActiveStrikeCraft_If_TheActiveDetachmentIsDone", "[battle][ai]")
{
    Unit & ground = add(type, 1, {.x = 6, .y = 10});
    ground.detachment = 1;
    ground.flags |= unit_flag::done;
    session->armies.at(1).cards.at(1) = &cheap;
    commitDetachment();
    session->selected = session->unitIndex(ground);
    decide();
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().source == 1);
    CHECK_FALSE(std::ranges::contains(events, Event{battle_event::FlyerLaunched{.unitIndex = 1}}));
}
