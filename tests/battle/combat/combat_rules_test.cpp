#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace
{

struct CloseCombat
{
    std::unique_ptr<Battlefield> field = std::make_unique<Battlefield>();
    BattleGame game{.battlefield = *field};
    UnitType left{
        .cost = 100,
        .flags = unit_type_flag::vehicle | unit_type_flag::armoured,
        .halfMovementRate = 4,
        .closeAssaultFactor = 7,
    };
    UnitType right{.cost = 100, .flags = unit_type_flag::vehicle | unit_type_flag::armoured, .closeAssaultFactor = 4};
    UnitTiming timing{};
    Unit * attacker = &field->units.front();
    Unit * defender = &field->units.at(1);

    CloseCombat()
    {
        game.random.counter = 7;
        field->battle = std::make_unique<Battle>();
        field->count = 2;
        timing.closeCombat.front().fill({.ms = {10}, .count = 1});
        attacker->unitType = &left;
        defender->unitType = &right;
        attacker->timing = defender->timing = &timing;
        attacker->flags = defender->flags = 1U;
        attacker->position = {.x = 10, .y = 10, .facing = board::standing(4)};
        defender->position = {.x = 10, .y = 11, .facing = board::standing(0)};
        defender->armyIndex = 1;
        attacker->engagements = 1;
        defender->engagements = 2;
        attacker->movementPoints = 8;
    }

    void charge()
    {
        REQUIRE(submit(game, battle_order::Charge{.target = 1}));
        REQUIRE(field->battle->activity.is(BattleActivity::CloseCombat));
    }

    void stopShot()
    {
        right.cost = 145;
        right.hits = 2;
        field->armies.at(1).losses.front() = 31;
        const Weapon gun{.penetration = 50};
        field->battle->shotCount = 1;
        auto & shot = field->battle->shots.front();
        shot = {.weapon = &gun, .target = 1, .tile = defender->position, .flight = {.remaining = 1, .sheet = -1}};
        shot.land(combat::ImpactResult::Stopped);
        advanceProjectiles(game, 1);
    }
};

struct ChargeChoice : CloseCombat
{
    DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&left}};

    ChargeChoice()
    {
        field->flags = session_flag::quickBattle;
        field->map.width = field->map.height = 24;
        field->map.tiles.allocate(576);
        field->search.routeCosts.allocate(576);
        field->search.influence.allocate(576);
        REQUIRE(field->map.tiles);
        REQUIRE(field->search.routeCosts);
        REQUIRE(field->search.influence);
        setOnlyHuman(*field, 1);
        field->viewer = 1;
        field->armies.front().cards.front() = &card;
        field->armies.front().moraleScore = field->armies.at(1).moraleScore = 100;
        field->battle->lastUnitIndex = -1;
        attacker->engagements = defender->engagements = 0;
        defender->position.y = 12;
    }

    bool charges()
    {
        giveAiOrder(game);
        return attacker->route.charging;
    }
};

} // namespace

TEST_CASE("CloseCombatRating_Should_ReduceInfantryStrengthForMissingSquadMembers", "[battle][combat]")
{
    const UnitType infantry{.flags = unit_type_flag::infantry, .closeAssaultFactor = 5};
    const Unit squad{.unitType = &infantry, .flags = unit_flag::squad, .squadMemberDelays = {1, 0, 1, 0}};
    CHECK(closeCombatRating(squad).score == 3);
}

TEST_CASE("CloseCombatRating_Should_CountOnlyUsableCloseCombatWeapons", "[battle][combat]")
{
    const Weapon blade{.flags = weapon_flag::closeCombat};
    const UnitType type{.closeAssaultFactor = 5, .count = 3, .weapon = {&blade, nullptr, &blade}};
    Unit fighter{.unitType = &type, .flags = unit_flag::multipleHits};
    fighter.disabledWeaponSlotsAndDrive = 1;
    CHECK(closeCombatRating(fighter).score == 6);
}

TEST_CASE("CloseCombatRating_Should_CombineWeaponAndUnitTraits", "[battle][combat]")
{
    const Weapon blade{.flags = 0x400U};
    const Weapon claw{.flags = 0x800U};
    const UnitType type{
        .flags = unit_type_flag::armoured | unit_type_flag::closeCombatTrait,
        .count = 2,
        .weapon = {&blade, &claw},
    };
    CHECK(closeCombatRating(Unit{.unitType = &type}).traits == 15U);
}

TEST_CASE_METHOD(ChargeChoice, "GiveAiOrder_Should_FavourAttacker_If_DefenderAlreadyFought", "[battle][combat]")
{
    const int advantage = GENERATE(0, 3, 4, 5);
    CAPTURE(advantage);
    defender->engagements = 1;
    right.closeAssaultFactor = static_cast<int8_t>(7 + advantage);
    CHECK(charges() == (advantage < 4));
}

TEST_CASE_METHOD(ChargeChoice, "GiveAiOrder_Should_ChargeOnlyWithAnAdvantageAtEqualCost", "[battle][combat]")
{
    const int strength = GENERATE(1, 2, 6, 7, 8, 12, 13);
    CAPTURE(strength);
    right.closeAssaultFactor = static_cast<int8_t>(strength);
    CHECK(charges() == (strength < 7));
}

TEST_CASE_METHOD(ChargeChoice, "GiveAiOrder_Should_LimitChargesAgainstFlyersToOneElevationStep", "[battle][combat]")
{
    const int altitude = GENERATE(15, 16, 17);
    CAPTURE(altitude);
    defender->flags |= unit_flag::flyer;
    defender->altitude = altitude;
    CHECK(charges() == (altitude <= 16));
}

TEST_CASE_METHOD(ChargeChoice, "GiveAiOrder_Should_ChargeOnlyWithinTheMovementAllowance", "[battle][combat]")
{
    const int points = GENERATE(3, 4, 5);
    CAPTURE(points);
    attacker->movementPoints = points;
    CHECK(charges() == (points >= 4));
}

TEST_CASE_METHOD(CloseCombat, "Charge_Should_ApplyArmourAndPriorEngagementRolls", "[battle][combat]")
{
    charge();
    const auto & result = field->battle->closeCombatScores;
    CHECK(std::array{result.front().score, result.back().score} == std::array{20, 11});
}

TEST_CASE_METHOD(CloseCombat, "Charge_Should_RollBothBaseDiceBeforeArmourAndEngagements", "[battle][combat]")
{
    static std::vector<std::string_view> draws;
    draws.clear();
    game.random.observe = [](const char * site, uint32_t, uint32_t, int) { draws.emplace_back(site); };
    charge();
    const std::vector<std::string_view> expected{
        "next_seeded:1",
        "assault_strength:1",
        "next_seeded:1",
        "assault_strength:2",
        "next_seeded:1",
        "assault_strength:3",
        "next_seeded:1",
        "assault_strength:4",
        "next_seeded:1",
        "assault_strength:5",
        "next_seeded:1",
        "assault_strength:5",
        "next_seeded:1",
        "assault_strength:6",
    };
    CHECK(draws == expected);
}

TEST_CASE_METHOD(CloseCombat, "AdvanceProjectiles_Should_ApportionLossAcrossHits_If_UnitHasMultipleHits", "[battle][combat]")
{
    defender->flags |= unit_flag::multipleHits;
    stopShot();
    CHECK(field->armies.at(1).losses.front() == 43);
}

TEST_CASE_METHOD(CloseCombat, "AdvanceProjectiles_Should_ChargeFullShare_If_MultipleHitsFlagIsClear", "[battle][combat]")
{
    stopShot();
    CHECK(field->armies.at(1).losses.front() == 79);
}

TEST_CASE("LossPercent_Should_IncludeLowUpdateBit", "[battle][combat]")
{
    CHECK(lossPercent(31, 100) == 31);
}

TEST_CASE("LossPercent_Should_ReturnZeroWithoutABaseline", "[battle][combat]")
{
    CHECK(lossPercent(31, 0) == 0);
}

TEST_CASE("WeaponReaches_Should_RejectPulsaShotInsideMinimumRange", "[battle][combat]")
{
    const auto pulsa = GENERATE(Weapon{.key = weapon_key::pulsaRokkit, .flags = 0xa0U, .range = 23},
                                Weapon{.key = weapon_key::pulsaRokkit, .flags = 0x800400e0U, .range = 120});
    CHECK_FALSE(weaponReaches(pulsa, 5));
    CHECK_FALSE(weaponReaches(pulsa, 11));
}

TEST_CASE("WeaponReaches_Should_AllowPulsaShotAtMinimumRange", "[battle][combat]")
{
    const auto pulsa = GENERATE(Weapon{.key = weapon_key::pulsaRokkit, .flags = 0xa0U, .range = 23},
                                Weapon{.key = weapon_key::pulsaRokkit, .flags = 0x800400e0U, .range = 120});
    CHECK(weaponReaches(pulsa, 12));
}
