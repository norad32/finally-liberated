#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/simulation.hpp"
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

struct Artillery : test_support::TwoUnits
{
    Weapon second{.flags = weapon_flag::indirectClass, .range = 16, .rateOfFire = 2};

    Artillery()
    {
        gun.flags = weapon_flag::indirectClass;
        gun.range = 16;
        shooter->position = {.x = 10, .y = 1, .facing = board::standing(4)};
    }

    void pair()
    {
        type.count = 2;
        type.weapon.at(1) = &second;
        type.weaponsInSlot.at(1) = 1;
    }

    bool fire(int range = 8)
    {
        return submit(*game, battle_order::FireAtLocation{.tile = {.x = 10, .y = 1 + range}}).has_value();
    }
};

} // namespace

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_IncludeBothLimitsOfABarrage", "[battle][weapons]")
{
    const int distance = GENERATE(3, 4, 5, 15, 16, 17);
    CAPTURE(distance);
    gun.flags |= weapon_flag::minimumRange;
    const bool inRange = (distance >= 4) && (distance <= 16);
    CHECK(fire(distance) == inRange);
    CHECK(battle->shotCount == static_cast<int>(inRange));
    CHECK(shooter->shotsRemaining == static_cast<int>(!inRange));
}

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_RequireTwelveTilesForAPulsaRokkit", "[battle][weapons]")
{
    const int distance = GENERATE(11, 12, 13);
    CAPTURE(distance);
    gun.key = 1052;
    gun.flags = weapon_flag::specialClass | weapon_flag::indirect | weapon_flag::minimumRange;
    battle->timing.missiles.front().key = gun.primary = 1;
    REQUIRE(fire(distance) == (distance >= 12));
    CHECK(battle->shotCount == static_cast<int>(distance >= 12));
    if (distance >= 12)
    {
        CHECK(std::holds_alternative<PulsaShot>(battle->shots.front().data));
        CHECK(sameTile(battle->areaFocus, battle->shots.front().tile));
    }
}

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_SkipDisabledWeaponSlotsBeforeTheFirstUsableGun", "[battle][weapons]")
{
    pair();
    shooter->flags |= unit_flag::multipleHits;
    shooter->disabledWeaponSlotsAndDrive = 1;
    REQUIRE(fire());
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().weapon == &second);
}

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_EndTheVolleyAtTheFirstEmptyWeaponSlot", "[battle][weapons]")
{
    pair();
    type.count = 3;
    type.weapon.at(1) = nullptr;
    type.weapon.at(2) = &second;
    type.weaponsInSlot.at(2) = 1;
    REQUIRE(fire());
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().weapon == &gun);
}

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_RefuseAMixedWeaponBankOnly_If_TheDirectGunCanReach", "[battle][weapons]")
{
    const int range = GENERATE(7, 8, 9);
    CAPTURE(range);
    pair();
    second.flags = 0;
    second.range = static_cast<uint8_t>(range);
    CHECK(fire() == (range < 8));
    CHECK(battle->shotCount == static_cast<int>(range < 8));
}

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_ReportTheFirstGunOnceForTheWholeVolley", "[battle][weapons]")
{
    pair();
    recordEvents();
    REQUIRE(fire());
    REQUIRE(battle->shotCount == 2);
    CHECK(std::ranges::count(events, Event{battle_event::ShotFired{.unitIndex = 0, .weapon = &gun}}) == 1);
}

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_RequireRoomForTheWholeVolley", "[battle][weapons]")
{
    const int available = GENERATE(1, 2, 3);
    CAPTURE(available);
    pair();
    for (Projectile & shot : battle->shots)
    {
        shot.weapon = &gun;
        shot.area = 1;
    }
    const int initial = static_cast<int>(battle->shots.size()) - available;
    battle->shotCount = initial;
    CHECK(fire() == (available >= 2));
    CHECK(battle->shotCount == initial + (available < 2 ? 0 : 2));
}

TEST_CASE_METHOD(Artillery,
                 "FireAtLocation_Should_BreakTheForceBubble_If_TheGunCannotFireAtPointBlankRange",
                 "[battle][weapons]")
{
    shooter->flags |= unit_flag::inForceBubble;
    gun.flags |= weapon_flag::minimumRange;
    REQUIRE_FALSE(fire());
    CHECK((shooter->flags & unit_flag::inForceBubble) == 0U);
    CHECK(shooter->shotsRemaining == 1);
}

TEST_CASE_METHOD(Artillery,
                 "FireAtLocation_Should_NotSpendAnotherWeaponBank_If_TheSelectedWeaponBankIsEmpty",
                 "[battle][weapons]")
{
    pair();
    type.split = 1;
    shooter->shotsRemaining = 0x10;
    CHECK_FALSE(fire());
    CHECK(shooter->shotsRemaining == 0x10);
}

TEST_CASE_METHOD(Artillery, "FireAtLocation_Should_NotFireWithoutASelection", "[battle][weapons]")
{
    battle->noSelection = true;
    CHECK_FALSE(fire());
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Artillery, "DispatchActivity_Should_AbandonPendingTileFire_If_ReviewStarts", "[battle][weapons]")
{
    shooter->position.facing = board::standing(3);
    REQUIRE(fire());
    REQUIRE(battle->activity.is(BattleActivity::RotatingToFire));
    session->review = 1;
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    CHECK(battle->shotCount == 0);
    CHECK(shooter->shotsRemaining == 1);
}
