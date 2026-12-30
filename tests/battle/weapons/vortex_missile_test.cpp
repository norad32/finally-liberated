#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <variant>

namespace
{

struct Vortex : test_support::Impact
{
    static constexpr uint32_t missile = weapon_flag::specialClass | 4U;
    static constexpr Position centre{.x = 10, .y = 14};

    Vortex()
    {
        foe.flags = unit_type_flag::vehicle;
        gun.flags = missile;
        shooter->position.facing = board::standing(4);
        for (auto & action : battle->timing.vortex)
        {
            action.count = 1;
            action.ms.fill(10);
        }
    }

    const Projectile & fire(uint32_t counter)
    {
        game->random.counter = counter;
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
        REQUIRE(battle->shotCount == 1);
        REQUIRE(std::holds_alternative<VortexShot>(battle->shots.front().data));
        return battle->shots.front();
    }

    void touchDown(int state = 3, Position tile = centre)
    {
        battle->movingBarrageCount = 1;
        battle->movingBarrages.front() = {.weapon = &gun, .centre = tile, .state = state, .vortex = true, .delay = 10};
        advanceMovingBarrages(*game, 10);
    }
};

} // namespace

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_DestroyEveryoneInsideAVortex", "[battle][weapons]")
{
    makeSquad();
    touchDown();
    CHECK(squadMembers() == 0);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_LeaveNoBodiesAfterAVortex", "[battle][weapons]")
{
    makeSquad();
    touchDown();
    REQUIRE(destroyed());
    CHECK(battle->lossCount == 0);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_SpareUnitsOutsideAVortex", "[battle][weapons]")
{
    target->position.y = GENERATE(14, 15, 16);
    CAPTURE(target->position.y);
    touchDown();
    CHECK(destroyed() == (target->position.y <= 15));
    CHECK_FALSE(shooter->isDestroyed());
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_WearDownATitanCaughtInAVortex", "[battle][weapons]")
{
    makeTitan();
    touchDown();
    REQUIRE_FALSE(destroyed());
    CHECK(target->hitsTaken == 1);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_DestroyATitanInAVortex_If_HullIsSpent", "[battle][weapons]")
{
    makeTitan();
    target->hitsTaken = 9;
    touchDown();
    CHECK(destroyed());
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_LetAVoidShieldAbsorbTheFirstVortexHit", "[battle][weapons]")
{
    makeTitan();
    titan.shieldType = shield_type::voidShield;
    target->shields = 1;
    touchDown();
    REQUIRE(target->shieldsDown == 1);
    CHECK(target->hitsTaken == 0);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_LetHeavyArmourStopAVortexHit", "[battle][weapons]")
{
    makeTitan();
    for (auto & row : titan.armour)
    {
        row.fill(120);
    }
    touchDown();
    CHECK(target->hitsTaken == 0);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_SwallowATitanOnlyOnceDuringRepeatedHits", "[battle][weapons]")
{
    makeTitan();
    target->hitsTaken = 9;
    game->random.counter = 7;
    recordEvents();
    touchDown();
    REQUIRE(destroyed());
    CHECK(std::ranges::count(events, Event{battle_event::SquadMemberLost{.unitIndex = 1}}) == 1);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_ContinueTheBarragePhaseAfterAVortexLands", "[battle][weapons]")
{
    battle->activity.activateMovingBarrages(false);
    touchDown();
    CHECK(battle->activity.is(BattleActivity::MovingBarrages));
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_CountFlightAltitudeTowardsVortexRange", "[battle][weapons]")
{
    const int altitude = GENERATE(0, 1, 2);
    const int distance = GENERATE(0, 1);
    CAPTURE(altitude, distance);
    foe.flags = unit_type_flag::flyer;
    target->flags |= unit_flag::flyer;
    target->altitude = altitude;
    target->position.y += distance;
    touchDown();
    CHECK(destroyed() == (distance + altitude <= 1));
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_LeaveEmbarkedUnitsOutOfTheVortex", "[battle][weapons]")
{
    target->flags |= unit_flag::embarked;
    touchDown();
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_SpareUnitsAsTheVortexExpires", "[battle][weapons]")
{
    const int state = GENERATE(0, 1, 2, 3);
    CAPTURE(state);
    touchDown(state);
    CHECK(destroyed() == (state >= 2));
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_RemoveAnExpiredVortexAfterItsLastFrame", "[battle][weapons]")
{
    touchDown(1);
    advanceMovingBarrages(*game, 10);
    advanceMovingBarrages(*game, 9);
    REQUIRE(battle->movingBarrageCount == 1);
    advanceMovingBarrages(*game, 1);
    CHECK(battle->movingBarrageCount == 0);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_LetTheVortexSettleWithoutStrikingTwice", "[battle][weapons]")
{
    makeTitan();
    touchDown();
    REQUIRE(target->hitsTaken == 1);
    advanceMovingBarrages(*game, 10);
    advanceMovingBarrages(*game, 10);
    REQUIRE(battle->movingBarrageCount == 1);
    CHECK(battle->movingBarrages.front().stage == MovingBarrageStage::Dormant);
    CHECK(target->hitsTaken == 1);
}

TEST_CASE_METHOD(Vortex, "DispatchActivity_Should_RestartTheVortexAtItsFirstFrame", "[battle][weapons]")
{
    battle->timing.vortex.at(1) = {.ms = {10, 20, 30}, .count = 3};
    battle->movingBarrageCount = 1;
    auto & vortex = battle->movingBarrages.front();
    vortex = {.weapon = &gun, .centre = centre, .state = 3, .vortex = true};
    vortex.action = 1;
    vortex.stage = MovingBarrageStage::Armed;
    vortex.frame = 1;
    vortex.delay = 5;
    game->now = 1000;
    battle->activity.activateMovingBarrages(false);
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    REQUIRE(vortex.stage == MovingBarrageStage::Touchdown);
    CHECK(vortex.frame == 0);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_StopADriftingVortexAtTheNorthernEdge", "[battle][weapons]")
{
    touchDown(4, {.x = 10, .y = -3});
    CHECK(battle->movingBarrages.front().centre.y == -4);
}

TEST_CASE_METHOD(Vortex, "AdvanceMovingBarrages_Should_SwallowUnitsAtTheEndOfAVortexDrift", "[battle][weapons]")
{
    target->position.y = 11;
    touchDown(5);
    REQUIRE_FALSE(destroyed());
    REQUIRE(battle->movingBarrages.front().centre.y == 11);
    advanceMovingBarrages(*game, 79);
    REQUIRE_FALSE(destroyed());
    advanceMovingBarrages(*game, 1000);
    CHECK(destroyed());
}

TEST_CASE_METHOD(Vortex, "AdvanceProjectiles_Should_PlaceAVortexInTheFiringArmysPhase", "[battle][weapons]")
{
    session->currentPlayer = 1;
    land(missile).data = VortexShot{};
    resolve();
    REQUIRE(battle->movingBarrageCount == 1);
    CHECK(battle->movingBarrages.front().owner == 1);
}

TEST_CASE_METHOD(Vortex, "AdvanceProjectiles_Should_DiscardAVortexMissileThatLeftTheMap", "[battle][weapons]")
{
    land(missile).data = VortexShot{.offMap = true};
    resolve();
    CHECK(battle->movingBarrageCount == 0);
}

TEST_CASE_METHOD(Vortex, "AdvanceProjectiles_Should_KeepExistingBarrages_If_TheLastSlotIsTaken", "[battle][weapons]")
{
    const int capacity = static_cast<int>(battle->movingBarrages.size());
    battle->movingBarrageCount = capacity;
    battle->movingBarrages.back().centre = {.x = 3, .y = 3};
    land(missile).data = VortexShot{};
    resolve();
    REQUIRE(battle->movingBarrageCount == capacity);
    CHECK(battle->movingBarrages.back().centre.x == 3);
}

TEST_CASE_METHOD(Vortex, "Fire_Should_ScatterAVortexMissileTwoTilesEast", "[battle][weapons]")
{
    const auto & shot = fire(5);
    CHECK(shot.tile.x == 14);
    CHECK(shot.tile.y == 14);
}

TEST_CASE_METHOD(Vortex, "Fire_Should_SkipTilesInsideAnExistingVortexWhileScattering", "[battle][weapons]")
{
    weapon::markVortex(session->map, {.x = 14, .y = 14});
    const auto & shot = fire(5);
    CHECK(shot.tile.x == 20);
}

TEST_CASE_METHOD(Vortex, "Fire_Should_MoveAVortexMissileOffAnOccupiedFieldEvenOnADirectHit", "[battle][weapons]")
{
    weapon::markVortex(session->map, {.x = 12, .y = 14});
    const auto & shot = fire(62);
    CHECK(shot.tile.x == 16);
    CHECK(shot.tile.y == 14);
}

TEST_CASE_METHOD(Vortex, "Fire_Should_CountBothScatterStepsAfterLeavingAnOccupiedField", "[battle][weapons]")
{
    weapon::markVortex(session->map, {.x = 12, .y = 14});
    const auto & shot = fire(5);
    CHECK(shot.tile.x == 18);
}

TEST_CASE_METHOD(Vortex, "Fire_Should_ClipVortexMissilesBeyondThePlayableRows", "[battle][weapons]")
{
    struct Aim
    {
        int row;
        int landing;
        bool offMap;
    };
    const auto aim = GENERATE(
        Aim{-2, -4, true}, Aim{-1, -1, false}, Aim{0, 0, false}, Aim{15, 15, false}, Aim{16, 16, false}, Aim{17, 16, true});
    CAPTURE(aim.row);
    shooter->position.y = aim.row - 2;
    target->position.y = aim.row;
    const auto & shot = fire(0);
    CHECK(shot.tile.y == aim.landing);
    CHECK(std::get<VortexShot>(shot.data).offMap == aim.offMap);
}

TEST_CASE_METHOD(Vortex, "Fire_Should_ClipVortexScatterAtTheSideEdges", "[battle][weapons]")
{
    const bool east = GENERATE(false, true);
    CAPTURE(east);
    shooter->position.x = target->position.x = east ? 20 : 3;
    const auto & shot = fire(east ? 5 : 17);
    REQUIRE(std::get<VortexShot>(shot.data).offMap);
    CHECK(shot.tile.x == (east ? 23 : 0));
}
