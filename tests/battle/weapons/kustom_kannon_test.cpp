#include "fl/battle/attack.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct Kannon : test_support::TwoUnits
{
    Kannon()
    {
        gun.flags = weapon_flag::effectClass | weapon_flag::kustomKannon;
        type.flags = unit_type_flag::vehicle;
        type.halfMovementRate = 4;
        shooter->position.facing = board::standing(4);
        shooter->movementPoints = 6;
        foe.armour.front() = {10, 10, 10, 10, 10};
    }

    void mountOnGargant()
    {
        type.flags = 0x70U;
        shooter->flags |= unit_flag::titan;
        shooter->weaponSlots.front() = &gun;
    }

    void fire(uint32_t counter)
    {
        game->random.counter = counter;
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    }
};

} // namespace

TEST_CASE_METHOD(Kannon, "Fire_Should_DestroyTheKustomKannonOnAMisfire", "[battle][kustom_kannon]")
{
    fire(0);
    CHECK(shooter->isDestroyed());
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_SpareTheGargantOnAMisfire", "[battle][kustom_kannon]")
{
    mountOnGargant();
    fire(0);
    CHECK_FALSE(shooter->isDestroyed());
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_LaunchBetweenTwoAndTenKustomKannonRounds", "[battle][kustom_kannon]")
{
    struct Volley
    {
        uint32_t counter;
        int rounds;
    };
    const auto volley = GENERATE(Volley{11, 2}, Volley{9, 3}, Volley{1, 9}, Volley{16, 10});
    CAPTURE(volley.counter);
    fire(volley.counter);
    CHECK(battle->shotCount == volley.rounds);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_KickTheKustomKannonBackOneTile", "[battle][kustom_kannon]")
{
    fire(11);
    REQUIRE(battle->shotCount == 2);
    CHECK(shooter->position.x == 10);
    CHECK(shooter->position.y == 9);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_KeepTheGargantInPlaceDuringAVolley", "[battle][kustom_kannon]")
{
    mountOnGargant();
    fire(11);
    REQUIRE(battle->shotCount == 2);
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_StopKustomKannonRecoilAtImpassableTerrain", "[battle][kustom_kannon]")
{
    Tile * behind = mapTile(session->map, 10, 9);
    REQUIRE(behind);
    behind->terrain = board::impassableTerrain;
    fire(11);
    REQUIRE(battle->shotCount == 2);
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_StopKustomKannonRecoilAtTheMapEdge", "[battle][kustom_kannon]")
{
    shooter->position.y = -4;
    target->position.y = 0;
    fire(11);
    REQUIRE(battle->shotCount == 2);
    CHECK(shooter->position.y == -4);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_SpaceKustomKannonHitsByTwoHundredMilliseconds", "[battle][kustom_kannon]")
{
    type.baseHitChance.front() = 100;
    fire(11);
    REQUIRE(battle->shotCount == 2);
    REQUIRE(battle->shots.front().result != combat::ImpactResult::None);
    REQUIRE(battle->shots.at(1).result != combat::ImpactResult::None);
    CHECK(battle->shots.at(1).flight.delay - battle->shots.front().flight.delay == 200);
}

TEST_CASE_METHOD(Kannon, "Fire_Should_SendMissedKustomKannonRoundsTogetherPastTheTarget", "[battle][kustom_kannon]")
{
    type.baseHitChance.front() = 0;
    fire(11);
    REQUIRE(battle->shotCount == 2);
    for (int i = 0; i < battle->shotCount; i++)
    {
        const auto & round = battle->shots.at(i);
        REQUIRE(round.result == combat::ImpactResult::None);
        CHECK(round.flight.delay == 1);
    }
    finishVolley();
    CHECK_FALSE(target->isDestroyed());
}

TEST_CASE_METHOD(Kannon, "Fire_Should_RepeatTheLastPenetrationWhenTheNextKustomKannonRoundMisses", "[battle][kustom_kannon]")
{
    type.baseHitChance.front() = 40;
    const int chance = hitChance(*session, *shooter, *target, 0);
    REQUIRE(chance >= 12);
    REQUIRE(chance < 67);
    // The accuracy rolls are 12 and 67. The second round keeps the first round's result.
    fire(25);
    REQUIRE(battle->shotCount == 2);
    REQUIRE(battle->shots.front().result == combat::ImpactResult::Penetrated);
    CHECK(battle->shots.at(1).result == combat::ImpactResult::Penetrated);
}
