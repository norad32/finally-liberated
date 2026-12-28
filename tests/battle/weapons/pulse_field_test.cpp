#include "battle/turn/turn.hpp"
#include "battle/weapons/pulse_field.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>

namespace
{

// Every frame of an energy field lasts ten milliseconds.
struct Fields : test_support::Skirmish
{
    static constexpr int frameMs = 10;
    static constexpr int endingState = 5;
    static constexpr int road = 2;
    static constexpr Position centre{.x = 18, .y = 18};

    Fields()
    {
        foe.flags = unit_type_flag::vehicle;

        battle->timing.pulse.fill({.ms = {frameMs}, .count = 1});

        for (Cell & cell : session->map.cells.view())
        {
            cell.terrain = road;
        }
    }

    Pulse & addField(MovingBarrageStage stage, int owner = 0)
    {
        Pulse & field = battle->pulses.at(battle->pulseCount++);
        field = Pulse{.weapon = &gun, .centre = centre, .owner = owner, .state = endingState, .radius = 1, .stage = stage};
        field.snapshot.terrain.fill(board::fieldTerrain);
        field.snapshot.height.fill(board::fieldTerrain);
        return field;
    }

    // The field lands with the first tick after its descent.
    void detonate(Pulse & field)
    {
        field.stage = MovingBarrageStage::Detonate;
        advancePulses(*game, frameMs);
    }

    [[nodiscard]] int terrain(Position position) const
    {
        return board::terrainKind(mapCell(session->map, position.x, position.y)->terrain);
    }
};

} // namespace

TEST_CASE_METHOD(Fields, "LaunchPulsaRokkit_Should_ReturnShot_If_TargetIsTooClose", "[battle][weapons]")
{
    shooter->shotsRemaining = 0;
    Projectile shot{.weapon = &gun, .cell = target->position};
    CHECK_FALSE(weapon::launchPulsaRokkit(*game, *shooter, shot));
    CHECK(shooter->shotsRemaining == weapon_bank::cost(2));
}

TEST_CASE_METHOD(Fields, "LaunchPulsaRokkit_Should_LandInsideMap", "[battle][weapons]")
{
    shooter->position = {.x = 1, .y = 1};
    Projectile shot{.weapon = &gun, .cell = {.x = 22, .y = 14}};
    battle->timing.missiles.front().key = gun.primary = 1;
    REQUIRE(weapon::launchPulsaRokkit(*game, *shooter, shot));
    CHECK(mapCell(session->map, shot.cell.x, shot.cell.y) != nullptr);
}

TEST_CASE_METHOD(Fields, "LandPulsaRokkit_Should_PlaceFieldWhereShotLands", "[battle][weapons]")
{
    const Projectile shot{.weapon = &gun, .cell = centre, .data = PulsaShot{}};
    weapon::landPulsaRokkit(*game, shot);
    REQUIRE(battle->pulseCount == 1);
    CHECK(battle->pulses.front().centre.x == centre.x);
    CHECK(battle->pulses.front().centre.y == centre.y);
}

TEST_CASE_METHOD(Fields, "LandPulsaRokkit_Should_PlaceNothing_If_ShotLeavesMap", "[battle][weapons]")
{
    const Projectile shot{.weapon = &gun, .cell = centre, .data = PulsaShot{.offMap = true}};
    weapon::landPulsaRokkit(*game, shot);
    CHECK(battle->pulseCount == 0);
}

TEST_CASE_METHOD(Fields, "MarkVortex_Should_CoverCentreAndNeighbours", "[battle][weapons]")
{
    weapon::markVortex(session->map, centre);
    CHECK(terrain(centre) == board::fieldTerrain);

    for (int direction = 0; direction < board::directions; direction++)
    {
        CHECK(terrain(board::adjacent(centre, direction)) == board::fieldTerrain);
    }
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_CoverGround_If_FieldDetonates", "[battle][weapons]")
{
    detonate(addField(MovingBarrageStage::Touchdown));
    CHECK(terrain(centre) == board::fieldTerrain);
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_RestoreGround_If_FieldCollapses", "[battle][weapons]")
{
    detonate(addField(MovingBarrageStage::Touchdown));
    advancePulses(*game, frameMs);
    CHECK(battle->pulseCount == 0);
    CHECK(terrain(centre) == road);
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_ThrowUnitClear_If_FieldDetonatesBeneathIt", "[battle][weapons]")
{
    target->position = centre;
    detonate(addField(MovingBarrageStage::Touchdown));
    CHECK(battle->pushCount == 1);
    CHECK(staggeredDistance(centre.x, centre.y, target->position.x, target->position.y) > 1);
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_LeaveTitanInPlace_If_FieldDetonatesBeneathIt", "[battle][weapons]")
{
    target->position = centre;
    target->flags |= unit_flag::titan;
    detonate(addField(MovingBarrageStage::Touchdown));
    CHECK(staggeredDistance(centre.x, centre.y, target->position.x, target->position.y) == 0);
}

TEST_CASE_METHOD(Fields, "ArmFields_Should_WaitForOwner", "[battle][weapons]")
{
    const Pulse & own = addField(MovingBarrageStage::Dormant, 0);
    const Pulse & other = addField(MovingBarrageStage::Dormant, 1);
    CHECK(armPulses(*battle, 0, false) == 1);
    CHECK(own.stage == MovingBarrageStage::Armed);
    CHECK(other.stage == MovingBarrageStage::Dormant);
}

TEST_CASE_METHOD(Fields, "ArmFields_Should_ArmEveryField_If_ActivationsAlternate", "[battle][weapons]")
{
    addField(MovingBarrageStage::Dormant, 0);
    addField(MovingBarrageStage::Dormant, 1);
    CHECK(armPulses(*battle, 0, true) == 2);
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_StartOneFieldAtATime", "[battle][weapons]")
{
    const Pulse & first = addField(MovingBarrageStage::Armed);
    const Pulse & second = addField(MovingBarrageStage::Armed);
    game->now = 1000;
    pollPulses(*game);
    pollPulses(*game);
    CHECK(first.stage == MovingBarrageStage::Touchdown);
    CHECK(second.stage == MovingBarrageStage::Armed);
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_PauseBetweenFields", "[battle][weapons]")
{
    const Pulse & field = addField(MovingBarrageStage::Armed);
    game->now = 1000;
    battle->lastEffect = 500;
    pollPulses(*game);
    CHECK(field.stage == MovingBarrageStage::Armed);
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_HandOverPhase_If_NoFieldIsLeft", "[battle][weapons]")
{
    game->now = 1000;
    pollPulses(*game);
    CHECK(battle->activity.is(BattleActivity::Handover));
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_MoveRoutedUnits_If_AnyAreWaiting", "[battle][weapons]")
{
    game->now = 1000;
    battle->activity.activatePulses(true);
    pollPulses(*game);
    CHECK(battle->activity.is(BattleActivity::MovingRoutedUnits));
}

TEST_CASE_METHOD(Fields, "AdvanceProjectiles_Should_PlaceField_If_PulsaRokkitLands", "[battle][weapons]")
{
    gun.flags = weapon_flag::specialClass;
    battle->shots.front() = {.weapon = &gun, .cell = centre, .flight = {.remaining = 1, .sheet = -1}, .data = PulsaShot{}};
    battle->shotCount = 1;
    advanceProjectiles(*game, 1);
    CHECK(battle->shotCount == 0);
    CHECK(battle->pulseCount == 1);
}
