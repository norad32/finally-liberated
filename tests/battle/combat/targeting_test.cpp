#include "battle/combat/targeting.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_test_macros.hpp>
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

TEST_CASE_METHOD(TwoUnits, "TargetValue_Should_BeZero_If_ArmourStopsEveryShot", "[battle][targeting]")
{
    foe.armour.front() = {100, 100, 100, 100, 100};
    CHECK(targetValue(*session, Dice{game->random}, *shooter, *target, 0) == 0);
}

TEST_CASE_METHOD(TwoUnits, "TargetValue_Should_ScaleCostByHitChance", "[battle][targeting]")
{
    CHECK(targetValue(*session, Dice{game->random}, *shooter, *target, 0) == 9200);
}

TEST_CASE_METHOD(TwoUnits, "TargetValue_Should_CountRemainingShieldsAndHull", "[battle][targeting]")
{
    foe.hits = 2;
    target->flags = unit_flag::multipleHits;
    target->shields = 3;
    target->shieldsDown = 1;
    CHECK(targetValue(*session, Dice{game->random}, *shooter, *target, 0) == 2300);
}

TEST_CASE_METHOD(TwoUnits, "TargetValue_Should_CountOneSquadMember_If_TargetIsSquad", "[battle][targeting]")
{
    target->flags = unit_flag::squad;
    target->squadMemberDelays = {1, 1, 0, 0, 1};
    CHECK(targetValue(*session, Dice{game->random}, *shooter, *target, 0) == 3066);
}

TEST_CASE_METHOD(TwoUnits, "TargetValue_Should_IgnoreTitans_If_WeaponLifts", "[battle][targeting]")
{
    constexpr uint32_t titan = 0x70U;
    gun.flags = 0x4000000bU;
    foe.flags = titan;
    CHECK(targetValue(*session, Dice{game->random}, *shooter, *target, 0) == 0);
}

TEST_CASE_METHOD(TwoUnits, "ChooseTarget_Should_FindEnemyInRange", "[battle][targeting]")
{
    chooseTarget(*session, *shooter, false);
    CHECK(shooter->target == 1);
}

TEST_CASE_METHOD(TwoUnits, "ChooseTarget_Should_ClearTarget_If_EnemyLeavesRange", "[battle][targeting]")
{
    gun.range = 3;
    shooter->target = 1;
    chooseTarget(*session, *shooter, false);
    CHECK(shooter->target == -1);
}

TEST_CASE_METHOD(TwoUnits, "ChooseTarget_Should_SkipAllies", "[battle][targeting]")
{
    session->armies.at(1).armyType = army_type::imperial;
    chooseTarget(*session, *shooter, false);
    CHECK(shooter->target == -1);
}

TEST_CASE_METHOD(TwoUnits, "ChooseTarget_Should_KeepTarget_If_StillInRange", "[battle][targeting]")
{
    add(foe, 1, {.x = 10, .y = 8});
    shooter->target = 1;
    chooseTarget(*session, *shooter, false);
    CHECK(shooter->target == 1);
}

TEST_CASE_METHOD(TwoUnits, "ChooseTarget_Should_MoveToNextEnemy_If_Cycling", "[battle][targeting]")
{
    add(foe, 1, {.x = 10, .y = 8});
    shooter->target = 1;
    chooseTarget(*session, *shooter, true);
    CHECK(shooter->target == 2);
}

namespace
{

// A power tower draws its strength from allies within six tiles.
struct Tower : TwoUnits
{
    Tower()
    {
        gun.flags = 0x4000000cU;
        foe.armour.front() = {100, 100, 100, 100, 100};
    }

    void support(int count)
    {
        for (int i = 0; i < count; i++)
        {
            add(type, 0, {.x = 10, .y = 7 + (i % 3)}).flags = unit_flag::squad;
        }
    }

    int value() { return targetValue(*session, Dice{game->random}, *shooter, *target, 0); }
};

} // namespace

TEST_CASE_METHOD(Tower, "TargetValue_Should_BeZero_If_TowerHasTooLittlePower", "[battle][targeting]")
{
    CHECK(value() == 0);
}

TEST_CASE_METHOD(Tower, "TargetValue_Should_Rise_If_SquadsPowerTheTower", "[battle][targeting]")
{
    support(12);
    CHECK(value() == 1152);
}

TEST_CASE_METHOD(TwoUnits, "ChooseTarget_Should_IgnoreDistantFlyer_If_WeaponIsNotAntiAir", "[battle][targeting]")
{
    foe.flags = 0x4000U;
    target->position.y = 18;
    chooseTarget(*session, *shooter, false);
    CHECK(shooter->target == -1);
}

TEST_CASE_METHOD(TwoUnits, "ChooseTarget_Should_ReachTwiceAsFar_If_AntiAirAimsAtFlyer", "[battle][targeting]")
{
    foe.flags = 0x4000U;
    gun.flags = 0x10U;
    gun.range = 4;
    target->position.y = 18;
    chooseTarget(*session, *shooter, false);
    CHECK(shooter->target == 1);
}
