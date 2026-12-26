#include "fl/battle.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/surface.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/patrol.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>

namespace
{

// The selected vehicle faces north with open ground ahead.
struct Orders : test_support::Skirmish
{
    Orders()
    {
        session->search.routeCosts.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        type.flags = unit_type_flag::launcher;
        type.speed = 4;
        shooter->movement = 8;
    }

    bool advance() { return issueOrder(game.get(), 10, 7); }
};

} // namespace

TEST_CASE_METHOD(Orders, "IssueOrder_Should_StartMoving", "[battle][orders]")
{
    REQUIRE(advance());
    CHECK(shooter->route.active);
    CHECK(shooter->movement == 6);
    CHECK(battle->phase.is(Phase::Moving));
}

TEST_CASE_METHOD(Orders, "IssueOrder_Should_BeRefused_If_AnotherActionIsRunning", "[battle][orders]")
{
    battle->phase.pause(100);
    CHECK_FALSE(advance());
}

TEST_CASE_METHOD(Orders, "IssueOrder_Should_BeRefused_If_MovementIsSpent", "[battle][orders]")
{
    shooter->movement = 0;
    CHECK_FALSE(advance());
}

TEST_CASE_METHOD(Orders, "IssueOrder_Should_BeRefused_If_UnitIsDugIn", "[battle][orders]")
{
    shooter->dugIn = true;
    CHECK_FALSE(advance());
}

TEST_CASE_METHOD(Orders, "IssueOrder_Should_BeRefused_If_DestinationIsOffTheMap", "[battle][orders]")
{
    CHECK_FALSE(issueOrder(game.get(), size, 7));
}

TEST_CASE_METHOD(Orders, "IssueOrder_Should_MoveOnlySelectedUnit", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 12, .y = 10});
    mate.movement = 8;
    REQUIRE(advance());
    CHECK_FALSE(mate.route.active);
}

TEST_CASE_METHOD(Orders, "IssueOrder_Should_MoveWholeDetachment_If_MovingInFormation", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 12, .y = 10});
    Unit & stranger = add(type, 0, {.x = 14, .y = 10});
    mate.movement = stranger.movement = 8;
    stranger.detachment = 1;
    session->moveInFormation = true;
    REQUIRE(advance());
    CHECK(mate.route.active);
    CHECK(mate.route.goal.x == 12);
    CHECK(mate.route.goal.y == 7);
    CHECK_FALSE(stranger.route.active);
}

TEST_CASE_METHOD(Orders, "UndoOrder_Should_RestorePositionAndMovement", "[battle][orders]")
{
    REQUIRE(advance());
    shooter->position = {.x = 10, .y = 7};
    undoOrder(game.get());
    CHECK(shooter->position.y == 10);
    CHECK(shooter->movement == 8);
    CHECK_FALSE(shooter->route.active);
}

TEST_CASE_METHOD(Orders, "UndoOrder_Should_WorkOnlyOnce", "[battle][orders]")
{
    REQUIRE(advance());
    undoOrder(game.get());
    shooter->movement = 3;
    undoOrder(game.get());
    CHECK(shooter->movement == 3);
}

TEST_CASE_METHOD(Orders, "AdjustFlight_Should_ChangeAltitude", "[battle][orders]")
{
    shooter->flags |= unit_flag::aircraft;
    shooter->altitude = 2 * board::elevationStep;
    CHECK(adjustFlight(game.get(), shooter, board::elevationStep));
    CHECK(shooter->altitude == 3 * board::elevationStep);
}

TEST_CASE_METHOD(Orders, "AdjustFlight_Should_LiftMarkerWithAircraft", "[battle][orders]")
{
    shooter->flags |= unit_flag::aircraft;
    shooter->altitude = 2 * board::elevationStep;
    REQUIRE(adjustFlight(game.get(), shooter, board::elevationStep));
    CHECK(session->battleView->marker_dz == board::elevationStep);
}

TEST_CASE_METHOD(Orders, "UndoOrder_Should_RefreshHint", "[battle][orders]")
{
    REQUIRE(advance());
    session->battleView->refresh_hint = false;
    undoOrder(game.get());
    CHECK(session->battleView->refresh_hint);
}

TEST_CASE_METHOD(Orders, "AdjustFlight_Should_BeRefused_If_AircraftWouldTouchGround", "[battle][orders]")
{
    shooter->flags |= unit_flag::aircraft;
    shooter->altitude = board::elevationStep;
    CHECK_FALSE(adjustFlight(game.get(), shooter, -board::elevationStep));
}

TEST_CASE_METHOD(Orders, "AdjustFlight_Should_BeRefused_If_UnitCannotFly", "[battle][orders]")
{
    CHECK_FALSE(adjustFlight(game.get(), shooter, board::elevationStep));
}

TEST_CASE_METHOD(test_support::Assault, "ChargeTarget_Should_KeepLastPath", "[battle][orders]")
{
    const std::unique_ptr<Game> game{new (std::nothrow) Game{}};
    REQUIRE(game);
    game->session.battle = std::make_unique<Battle>();
    game->session.turn = 1;
    auto & attacker = game->session.units.front();
    attacker = session->units.front();
    game->session.units.at(1) = session->units.at(1);
    attacker.route.runs.front() = Run{.length = 2, .direction = 1};
    chargeTarget(game.get(), &attacker, &game->session.units.at(1));
    CHECK(attacker.route.runs.front().length == 2);
}

namespace
{

// The human leads army two and watches army one, which the AI plays.
struct WatchedMove : Orders
{
    WatchedMove()
    {
        session->search.influence.allocate(size_t{size} * size);
        REQUIRE(session->search.influence);
        session->zoom = 2;
        game->options.watch_ai = 1;
        session->turn = 0;
        session->owner = 1;
        shooter->flags |= 1U;
        // Nobody is left to spot the unit on the way.
        target->flags |= unit_flag::destroyed;
    }
};

} // namespace

TEST_CASE_METHOD(WatchedMove, "AiMove_Should_ArriveAtOnce_If_PlayerCannotSeeTheUnit", "[battle][orders]")
{
    aiMove(game.get(), shooter, 10, 7);
    CHECK(shooter->position.y == 7);
}

TEST_CASE_METHOD(WatchedMove, "AiMove_Should_MoveStepByStep_If_PlayerSeesTheUnit", "[battle][orders]")
{
    shooter->flags |= 2U;
    aiMove(game.get(), shooter, 10, 7);
    CHECK(shooter->position.y > 7);
}

TEST_CASE_METHOD(Orders, "ChargeTarget_Should_EndInCloseCombat_If_NoArtworkIsLoaded", "[battle][orders]")
{
    constexpr int south = 4;
    add(foe, 1, {.x = 20, .y = 20});
    shooter->art = target->art = nullptr;
    shooter->position.facing = board::standing(south);
    shooter->target = 1;
    type.closeAssaultFactor = 20;
    timing->idle.fill({.ms = 100});
    timing->closeCombat.front().fill({.ms = {10}, .count = 1});
    timing->drive.front().at(south) = {.steps = {{{.ms = 10, .dy = 1}}}, .count = 1};
    session->zoom = 2; // The whole map fits, so the view never pans.
    game->x = canvas::width - 1;
    game->y = canvas::height - 1;
    game->screen = Screen::Battle;
    battle->speed = 1;
    game->timers.schedule(battle->phaseTimer, battle, 200, 0);
    game->timers.schedule(battle->animation, battle, 10, 0);
    chargeTarget(game.get(), shooter, target);

    const auto isLost = [this] { return (target->flags & unit_flag::destroyed) != 0U; };

    for (uint32_t now = 10; (now <= 5000) && !isLost(); now += 10)
    {
        pollGame(game.get(), now);
    }

    CHECK(isLost());
}

namespace
{

struct DigIn : Orders
{
    DigIn()
    {
        type.flags = unit_type_flag::infantry;
        type.count = 1;
        shooter->flags |= unit_flag::squad;
        timing->idleCount.fill(1);
    }
};

} // namespace

TEST_CASE_METHOD(DigIn, "DigIn_Should_SpendMovementAndShots", "[battle][orders]")
{
    REQUIRE(digIn(*game, *shooter) == DigInResult::Started);
    CHECK((shooter->digging && (shooter->movement == 0) && (shooter->uses == 0)));
}

TEST_CASE_METHOD(DigIn, "DigIn_Should_BeRefused_If_SquadHasMoved", "[battle][orders]")
{
    shooter->movement = type.speed - 1;
    CHECK(digIn(*game, *shooter) == DigInResult::Refused);
}

TEST_CASE_METHOD(DigIn, "DigIn_Should_BeRefused_If_BattleIsInCity", "[battle][orders]")
{
    session->map.city = true;
    CHECK(digIn(*game, *shooter) == DigInResult::WrongGround);
}
