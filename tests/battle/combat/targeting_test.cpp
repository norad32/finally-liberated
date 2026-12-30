#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>

using test_support::TwoUnits;

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_RiseAtCloseRange", "[battle][targeting]")
{
    CHECK(hitChance(*session, *shooter, *target, 0) == 92);
}

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_FallAtLongRange", "[battle][targeting]")
{
    shooter->position.y = 0;
    target->position.y = 15;
    CHECK(hitChance(*session, *shooter, *target, 0) == 70);
}

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_Drop_If_TargetIsEntrenched", "[battle][targeting]")
{
    target->entrenched = true;
    CHECK(hitChance(*session, *shooter, *target, 0) == 73);
}

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_Rise_If_DetachmentIsExperienced", "[battle][targeting]")
{
    session->campaignRegimentCount = 1;
    session->armies.front().roster.experience.front() = 2;
    CHECK(hitChance(*session, *shooter, *target, 0) == 105);
}

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_BeZero_If_WeaponSlotIsEmpty", "[battle][targeting]")
{
    CHECK(hitChance(*session, *shooter, *target, 1) == 0);
}

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_IgnoreBothCoverAndEntrenchmentForWeaponsThatBypassCover", "[battle][targeting]")
{
    Tile * tile = mapTile(session->map, 10, 14);
    REQUIRE(tile);
    tile->flags = 6;
    target->entrenched = true;
    gun.flags = weapon_flag::ignoresCover;
    CHECK(hitChance(*session, *shooter, *target, 0) == 92);
}

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_SkipRangeAdjustmentForAZeroRangeWeapon", "[battle][targeting]")
{
    gun.range = 0;
    CHECK(hitChance(*session, *shooter, *target, 0) == 80);
}

TEST_CASE_METHOD(TwoUnits, "HitChance_Should_BeZeroForAnOffMapTarget", "[battle][targeting]")
{
    target->position.x = -1;
    CHECK(hitChance(*session, *shooter, *target, 0) == 0);
}

namespace
{

struct Gunner : TwoUnits
{
    DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&type}};
    UnitType alternative{.flags = unit_type_flag::vehicle};

    Gunner()
    {
        session->flags = session_flag::quickBattle;
        session->currentPlayer = 1;
        session->search.routeCosts.allocate(size_t{size} * size);
        session->search.influence.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        REQUIRE(session->search.influence);
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 100;
        session->armies.at(1).cards.front() = &card;
        battle->lastUnitIndex = -1;
        type.flags = unit_type_flag::vehicle;
        foe.flags = unit_type_flag::vehicle;
        shooter->armyIndex = 1;
        target->armyIndex = 0;
    }

    void decide() { REQUIRE(giveAiOrder(*game) == BattleActivityResult::Stop); }

    // The farther target has one hit point per percentage point of accuracy, so its price breaks the tie.
    void compare(int price, int hits = 90)
    {
        alternative.cost = static_cast<int16_t>(price);
        alternative.hits = static_cast<uint8_t>(hits);
        add(alternative, 0, {.x = 10, .y = 5}).flags |= unit_flag::multipleHits;
        decide();
        REQUIRE(battle->shotCount > 0);
    }
};

} // namespace

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_HoldFire_If_ArmourStopsEveryShot", "[battle][targeting]")
{
    foe.armour.fill({0, 5, 100, 100, 100});
    decide();
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_OnlyUseTheBubbleChukkaAgainstNonInfantry", "[battle][targeting]")
{
    const auto kind = GENERATE(unit_type_flag::infantry, unit_type_flag::vehicle);
    CAPTURE(kind);
    gun.key = weapon_key::bubbleChukka;
    foe.flags = kind;
    decide();
    CHECK(shooter->shotsRemaining == (kind == unit_type_flag::infantry ? 1 : 0));
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_CapAccuracyAtOneHundredWhileChoosingBetweenTargets", "[battle][targeting]")
{
    type.baseHitChance.front() = 100;
    compare(10001, 100);
    CHECK(shooter->target == 2);
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_ScaleCostByHitChance", "[battle][targeting]")
{
    const int price = GENERATE(9199, 9200, 9201);
    CAPTURE(price);
    compare(price);
    CHECK(shooter->target == (price > 9200 ? 2 : 1));
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_CountRemainingShieldsAndHull", "[battle][targeting]")
{
    foe.hits = 2;
    target->flags = unit_flag::multipleHits;
    target->shields = 3;
    target->shieldsDown = 1;
    const int price = GENERATE(2299, 2300, 2301);
    CAPTURE(price);
    compare(price);
    CHECK(shooter->target == (price > 2300 ? 2 : 1));
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_CountOneSquadMember_If_TargetIsSquad", "[battle][targeting]")
{
    target->flags = unit_flag::squad;
    target->squadMemberDelays = {1, 1, 0, 0, 1};
    const int price = GENERATE(3065, 3066, 3067);
    CAPTURE(price);
    compare(price);
    CHECK(shooter->target == (price > 3066 ? 2 : 1));
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_IgnoreTitans_If_WeaponLifts", "[battle][targeting]")
{
    gun.flags = weapon_flag::effectClass | weapon_flag::liftaDroppa;
    foe.flags = 0x70U;
    decide();
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_DiscountWalkersAndSuperHeaviesForALiftaDroppa", "[battle][targeting]")
{
    const auto kind = GENERATE(0x40U, 0x60U);
    const int price = GENERATE(65, 66, 67);
    CAPTURE(kind, price);
    gun.flags = weapon_flag::effectClass | weapon_flag::liftaDroppa;
    foe.flags = kind;
    compare(price);
    CHECK(shooter->target == (price > 66 ? 2 : 1));
}

TEST_CASE_METHOD(Gunner, "GiveAiOrder_Should_ChooseTheCloserEnemy_If_ItsRatingTiesALaterScan", "[battle][targeting]")
{
    gun.flags = weapon_flag::effectClass | weapon_flag::liftaDroppa;
    add(foe, 0, {.x = 10, .y = 7});
    decide();
    CHECK(shooter->target == 2);
}

TEST_CASE_METHOD(TwoUnits, "Select_Should_FindEnemyInRange", "[battle][targeting]")
{
    REQUIRE(submit(*game, battle_order::Select{}));
    CHECK(shooter->target == 1);
}

TEST_CASE_METHOD(TwoUnits, "Select_Should_ClearTarget_If_EnemyLeavesRange", "[battle][targeting]")
{
    gun.range = 3;
    shooter->target = 1;
    REQUIRE(submit(*game, battle_order::Select{}));
    CHECK(shooter->target == -1);
}

TEST_CASE_METHOD(TwoUnits, "Select_Should_SkipAllies", "[battle][targeting]")
{
    session->armies.at(1).armyType = army_type::imperial;
    REQUIRE(submit(*game, battle_order::Select{}));
    CHECK(shooter->target == -1);
}

TEST_CASE_METHOD(TwoUnits, "Select_Should_KeepTarget_If_StillInRange", "[battle][targeting]")
{
    add(foe, 1, {.x = 10, .y = 8});
    shooter->target = 1;
    REQUIRE(submit(*game, battle_order::Select{}));
    CHECK(shooter->target == 1);
}

TEST_CASE_METHOD(TwoUnits, "CycleTarget_Should_MoveToNextEnemy_If_Cycling", "[battle][targeting]")
{
    add(foe, 1, {.x = 10, .y = 8});
    shooter->target = 1;
    REQUIRE(submit(*game, battle_order::CycleTarget{}));
    CHECK(shooter->target == 2);
}

TEST_CASE_METHOD(TwoUnits, "CycleTarget_Should_RetainTheOnlyEnemyInRange", "[battle][targeting]")
{
    add(foe, 1, {.x = 10, .y = 8}).flags |= unit_flag::destroyed;
    shooter->target = 1;
    REQUIRE(submit(*game, battle_order::CycleTarget{}));
    CHECK(shooter->target == 1);
}

TEST_CASE_METHOD(TwoUnits, "Select_Should_RespectTheMinimumRangeOfAnIndirectWeapon", "[battle][targeting]")
{
    const int distance = GENERATE(0, 4, 5, 6);
    CAPTURE(distance);
    target->position.y = shooter->position.y + distance;
    target->flags |= 1U;
    gun.flags = weapon_flag::indirectClass | weapon_flag::minimumRange;
    REQUIRE(submit(*game, battle_order::Select{}));
    CHECK(shooter->target == (distance < 5 ? -1 : 1));
}

namespace
{

// A power tower draws its strength from allies within six tiles.
struct Tower : Gunner
{
    Tower()
    {
        gun.flags = weapon_flag::effectClass | weapon_flag::weirdboyTower;
        foe.armour.front() = {100, 100, 100, 100, 100};
    }

    void support(int count)
    {
        for (int i = 0; i < count; i++)
        {
            add(type, 1, {.x = 12, .y = 7 + (i % 3)}).flags = unit_flag::squad;
        }
    }
};

} // namespace

TEST_CASE_METHOD(Tower, "GiveAiOrder_Should_HoldFire_If_TowerHasTooLittlePower", "[battle][targeting]")
{
    decide();
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Tower, "GiveAiOrder_Should_DeclineAShot_If_TheTowerPreviewOverloads", "[battle][targeting]")
{
    support(20);
    game->random.counter = 0;
    decide();
    CHECK(battle->shotCount == 0);
    CHECK(shooter->shotsRemaining == 1);
}

TEST_CASE_METHOD(Tower, "GiveAiOrder_Should_RateArmouredTargetsHigher_If_SquadsPowerTheTower", "[battle][targeting]")
{
    const int price = GENERATE(1151, 1152, 1153);
    CAPTURE(price);
    support(12);
    compare(price, 48);
    CHECK(shooter->target == (price > 1152 ? 14 : 1));
}

TEST_CASE_METHOD(TwoUnits, "Select_Should_IgnoreDistantFlyer_If_WeaponIsNotAntiAir", "[battle][targeting]")
{
    foe.flags = 0x4000U;
    target->position.y = 18;
    REQUIRE(submit(*game, battle_order::Select{}));
    CHECK(shooter->target == -1);
}

TEST_CASE_METHOD(TwoUnits, "Select_Should_ReachTwiceAsFar_If_AntiAirAimsAtFlyer", "[battle][targeting]")
{
    foe.flags = 0x4000U;
    gun.flags = 0x10U;
    gun.range = 4;
    target->position.y = 18;
    REQUIRE(submit(*game, battle_order::Select{}));
    CHECK(shooter->target == 1);
}
