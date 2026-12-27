#include "battle/turn/round.hpp"
#include "battle/weapons/pulse_field.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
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
    static constexpr Position center{.x = 18, .y = 18};

    Fields()
    {
        foe.flags = unit_type_flag::vehicle;

        battle->timing.pulse.fill({.ms = {frameMs}, .count = 1});

        for (Cell & cell : session->map.cells.view())
        {
            cell.terrain = road;
        }
    }

    Pulse & addField(PulsePhase phase, int owner = 0)
    {
        Pulse & field = battle->pulses.at(battle->pulseCount++);
        field = Pulse{.weapon = &gun, .center = center, .owner = owner, .state = endingState, .radius = 1, .phase = phase};
        field.snapshot.terrain.fill(board::fieldTerrain);
        field.snapshot.height.fill(board::fieldTerrain);
        return field;
    }

    // The field lands with the first tick after its descent.
    void detonate(Pulse & field)
    {
        field.phase = PulsePhase::Detonate;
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
    shooter->uses = 0;
    Projectile shot{.weapon = &gun, .cell = target->position};
    CHECK_FALSE(weapon::launchPulsaRokkit(*game, *shooter, shot));
    CHECK(shooter->uses == weapon_bank::cost(2));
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
    const Projectile shot{.weapon = &gun, .cell = center, .data = PulsaShot{}};
    weapon::landPulsaRokkit(*game, shot);
    REQUIRE(battle->pulseCount == 1);
    CHECK(battle->pulses.front().center.x == center.x);
    CHECK(battle->pulses.front().center.y == center.y);
}

TEST_CASE_METHOD(Fields, "LandPulsaRokkit_Should_PlaceNothing_If_ShotLeavesMap", "[battle][weapons]")
{
    const Projectile shot{.weapon = &gun, .cell = center, .data = PulsaShot{.offMap = true}};
    weapon::landPulsaRokkit(*game, shot);
    CHECK(battle->pulseCount == 0);
}

TEST_CASE_METHOD(Fields, "MarkVortex_Should_CoverCenterAndNeighbours", "[battle][weapons]")
{
    weapon::markVortex(session->map, center);
    CHECK(terrain(center) == board::fieldTerrain);

    for (int direction = 0; direction < board::directions; direction++)
    {
        CHECK(terrain(board::adjacent(center, direction)) == board::fieldTerrain);
    }
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_CoverGround_If_FieldDetonates", "[battle][weapons]")
{
    detonate(addField(PulsePhase::Touchdown));
    CHECK(terrain(center) == board::fieldTerrain);
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_RestoreGround_If_FieldCollapses", "[battle][weapons]")
{
    detonate(addField(PulsePhase::Touchdown));
    advancePulses(*game, frameMs);
    CHECK(battle->pulseCount == 0);
    CHECK(terrain(center) == road);
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_ThrowUnitClear_If_FieldDetonatesBeneathIt", "[battle][weapons]")
{
    target->position = center;
    detonate(addField(PulsePhase::Touchdown));
    CHECK(battle->pushCount == 1);
    CHECK(staggeredDistance(center.x, center.y, target->position.x, target->position.y) > 1);
}

TEST_CASE_METHOD(Fields, "AdvancePulses_Should_LeaveTitanInPlace_If_FieldDetonatesBeneathIt", "[battle][weapons]")
{
    target->position = center;
    target->flags |= unit_flag::titan;
    detonate(addField(PulsePhase::Touchdown));
    CHECK(staggeredDistance(center.x, center.y, target->position.x, target->position.y) == 0);
}

TEST_CASE_METHOD(Fields, "ArmFields_Should_WaitForOwner", "[battle][weapons]")
{
    const Pulse & own = addField(PulsePhase::Dormant, 0);
    const Pulse & other = addField(PulsePhase::Dormant, 1);
    CHECK(armPulses(*battle, 0, false) == 1);
    CHECK(own.phase == PulsePhase::Armed);
    CHECK(other.phase == PulsePhase::Dormant);
}

TEST_CASE_METHOD(Fields, "ArmFields_Should_ArmEveryField_If_ActivationsAlternate", "[battle][weapons]")
{
    addField(PulsePhase::Dormant, 0);
    addField(PulsePhase::Dormant, 1);
    CHECK(armPulses(*battle, 0, true) == 2);
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_StartOneFieldAtATime", "[battle][weapons]")
{
    const Pulse & first = addField(PulsePhase::Armed);
    const Pulse & second = addField(PulsePhase::Armed);
    game->now = 1000;
    pollPulses(*game);
    pollPulses(*game);
    CHECK(first.phase == PulsePhase::Touchdown);
    CHECK(second.phase == PulsePhase::Armed);
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_PauseBetweenFields", "[battle][weapons]")
{
    const Pulse & field = addField(PulsePhase::Armed);
    game->now = 1000;
    battle->lastEffect = 500;
    pollPulses(*game);
    CHECK(field.phase == PulsePhase::Armed);
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_HandOverTurn_If_NoFieldIsLeft", "[battle][weapons]")
{
    game->now = 1000;
    pollPulses(*game);
    CHECK(battle->phase.is(Phase::Handover));
}

TEST_CASE_METHOD(Fields, "PollPulses_Should_StartWithdrawal_If_UnitsRetreat", "[battle][weapons]")
{
    game->now = 1000;
    battle->phase.activatePulses(true);
    pollPulses(*game);
    CHECK(battle->phase.is(Phase::Withdrawing));
}

TEST_CASE_METHOD(Fields, "AdvanceProjectiles_Should_PlaceField_If_PulsaRokkitLands", "[battle][weapons]")
{
    gun.flags = weapon_flag::specialClass;
    battle->shots.front() = {.weapon = &gun, .cell = center, .flight = {.remaining = 1, .sheet = -1}, .data = PulsaShot{}};
    battle->shotCount = 1;
    advanceProjectiles(*game, 1);
    CHECK(battle->shotCount == 0);
    CHECK(battle->pulseCount == 1);
}
