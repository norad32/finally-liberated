#include "battle/combat/combat_rules.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace
{

struct CloseCombat
{
    static constexpr UnitType left{.flags = 0x8000U, .closeAssaultFactor = 7};
    static constexpr UnitType right{.flags = 0x8000U, .closeAssaultFactor = 4};
    Unit attacker{.unitType = &left, .engagements = 1};
    Unit defender{.unitType = &right, .engagements = 2};
    Random random{.counter = 7};
    std::array<CloseCombatScore, 2> result{};
};

} // namespace

TEST_CASE("CloseCombatRating_Should_ReduceInfantryStrengthForMissingSquadMembers", "[battle][combat]")
{
    const UnitType infantry{.flags = unit_type_flag::infantry, .closeAssaultFactor = 5};
    const Unit squad{.unitType = &infantry, .flags = unit_flag::squad, .squadMemberDelays = {1, 0, 1, 0}};
    CHECK(closeCombatRating(squad).score == 3);
}

TEST_CASE("ResolveCloseCombat_Should_FavourAttacker_If_DefenderAlreadyFought", "[battle][combat]")
{
    const UnitType infantry{.closeAssaultFactor = 5};
    const Unit attacker{.unitType = &infantry};
    const Unit defender{.unitType = &infantry, .engagements = 1};
    std::array<CloseCombatScore, 2> estimate{};
    resolveCloseCombat(attacker, defender, std::nullopt, estimate);
    CHECK(estimate.front().score - estimate.back().score == 4);
}

TEST_CASE_METHOD(CloseCombat, "ResolveCloseCombat_Should_ApplyArmourAndPriorEngagementRolls", "[battle][combat]")
{
    resolveCloseCombat(attacker, defender, Dice{random}, result);
    CHECK(std::array{result.front().score, result.back().score} == std::array{20, 11});
}

TEST_CASE_METHOD(CloseCombat, "ResolveCloseCombat_Should_RollBothBaseDiceBeforeArmourAndEngagements", "[battle][combat]")
{
    static std::vector<std::string_view> draws;
    draws.clear();
    random.observe = [](const char * site, uint32_t, uint32_t, int) { draws.emplace_back(site); };
    resolveCloseCombat(attacker, defender, Dice{random}, result);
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

TEST_CASE("ChargeLoss_Should_ApportionLossAcrossHits_If_UnitHasMultipleHits", "[battle][combat]")
{
    const UnitType type{.cost = 145, .hits = 2};
    const Unit unit{.unitType = &type, .flags = unit_flag::multipleHits};
    CHECK(chargeLoss(31, unit, 3) == 43);
}

TEST_CASE("ChargeLoss_Should_ChargeFullShare_If_MultipleHitsFlagIsClear", "[battle][combat]")
{
    const UnitType type{.cost = 145, .hits = 2};
    const Unit unit{.unitType = &type};
    CHECK(chargeLoss(31, unit, 3) == 79);
}

TEST_CASE("LossPercent_Should_IncludeLowUpdateBit", "[battle][combat]")
{
    CHECK(lossPercent(31, 100) == 31);
}

TEST_CASE("LossPenalty_Should_StopIncreasingAtTotalLoss", "[battle][combat]")
{
    CHECK(lossPenalty(110) == 50);
}

TEST_CASE("WeaponReaches_Should_RejectPulsaShotInsideMinimumRange", "[battle][combat]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass | weapon_flag::minimumRange, .range = 32};
    CHECK_FALSE(weaponReaches(pulsa, 11));
}

TEST_CASE("WeaponReaches_Should_AllowPulsaShotAtMinimumRange", "[battle][combat]")
{
    const Weapon pulsa{.key = 1052, .flags = weapon_flag::specialClass | weapon_flag::minimumRange, .range = 32};
    CHECK(weaponReaches(pulsa, 12));
}
