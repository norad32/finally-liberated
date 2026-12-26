#include "fl/battle.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>

namespace
{

// The computer moves the Orks. Its only gunner has the human's unit in range.
struct ComputerTurn : test_support::Skirmish
{
    DetachmentCard cheap{.price = 100, .count = 1, .unitTypes = {&foe}};
    DetachmentCard expensive{.price = 200, .count = 1, .unitTypes = {&foe}};

    ComputerTurn()
    {
        session->flags = match_flag::quickBattle;
        session->turn = 1;
        battle->scores.allocate(size_t{size} * size);
        battle->influence.allocate(size_t{size} * size);
        REQUIRE(battle->scores);
        REQUIRE(battle->influence);
        battle->lastUnitIndex = -1;
        session->armies.front().points = session->armies.at(1).points = 100;
        session->armies.at(1).cards.front() = &expensive;
        type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
        foe.flags = unit_type_flag::launcher;
        foe.count = 1;
        foe.first.front() = 1;
        foe.second.front() = 80;
        foe.weapon.front() = &gun;
        foe.speed = 4;
        target->uses = 1;
    }

    // The second detachment is cheaper than the first.
    Unit & addDetachment()
    {
        Unit & unit = add(foe, 1, {.x = 12, .y = 14});
        unit.detachment = 1;
        unit.uses = 1;
        session->armies.at(1).cards.at(1) = &cheap;
        return unit;
    }

    [[nodiscard]] bool spent(int detachment) const
    {
        return (session->armies.at(1).detachmentFlags.at(detachment) & detachment_flag::spent) != 0U;
    }
};

} // namespace

TEST_CASE_METHOD(ComputerTurn, "ComputerOrder_Should_FireAtEnemyInRange", "[battle][computer]")
{
    computerOrder(game.get());
    CHECK(battle->shot_count == 1);
    CHECK(target->target == 0);
    CHECK(target->uses == 0);
}

TEST_CASE_METHOD(ComputerTurn, "ComputerOrder_Should_ChooseCheapestDetachment", "[battle][computer]")
{
    const Unit & second = addDetachment();
    computerOrder(game.get());
    CHECK(session->selected == session->unitIndex(&second));
}

TEST_CASE_METHOD(ComputerTurn,
                 "ComputerOrder_Should_ChooseMostExpensiveDetachment_If_ActivationsAlternate",
                 "[battle][computer]")
{
    game->shared_turn = 1;
    addDetachment();
    computerOrder(game.get());
    CHECK(session->selected == session->unitIndex(target));
}

TEST_CASE_METHOD(ComputerTurn, "ComputerOrder_Should_FinishDetachment_If_ItCanDoNothing", "[battle][computer]")
{
    target->uses = 0;
    computerOrder(game.get());
    CHECK(spent(0));
    CHECK(session->turn == 1);
}

TEST_CASE_METHOD(ComputerTurn, "ComputerOrder_Should_EndTurn_If_EveryDetachmentIsFinished", "[battle][computer]")
{
    session->armies.at(1).detachmentFlags.front() = detachment_flag::spent;
    computerOrder(game.get());
    CHECK(session->turn == 0);
}

TEST_CASE_METHOD(ComputerTurn, "ComputerOrder_Should_ApproachEnemy_If_OutOfRange", "[battle][computer]")
{
    session->zoom = 2; // The whole map is in view, so the camera stays where it is.
    gun.range = 3;
    target->position = {.x = 10, .y = 18};
    target->movement = 4;
    computerOrder(game.get());
    const Position goal = target->route.goal;
    CHECK(battle->shot_count == 0);
    CHECK(staggeredDistance(goal.x, goal.y, shooter->position.x, shooter->position.y) < 8);
}

TEST_CASE_METHOD(ComputerTurn, "Recall_Should_TakeAircraftOffTheMap", "[battle][computer]")
{
    battle->sortie = target;
    air_support::recall(session);
    CHECK(battle->sortie == nullptr);
    CHECK((target->flags & unit_flag::destroyed) != 0U);
    CHECK(target->position.y == -2);
    CHECK(target->returning.remaining > 0);
}
