#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace
{

struct Threat : test_support::TwoUnits
{
    DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&foe}};

    Threat()
    {
        session->flags = session_flag::quickBattle;
        session->currentPlayer = 1;
        session->search.routeCosts.allocate(size_t{size} * size);
        session->search.influence.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        REQUIRE(session->search.influence);
        session->armies.front().companies = session->armies.at(1).companies = 1;
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 100;
        session->armies.at(1).cards.front() = &card;
        battle->lastUnitIndex = -1;
        foe.flags = unit_type_flag::infantry;
        foe.halfMovementRate = 4;
        target->movementPoints = 4;
        target->route.goal = target->position;
        gun.range = 4;
        std::ranges::fill(session->map.tiles.view(), Tile{.sealed = true});
        tile(14) = {};
        tile(13) = {.terrain = board::buildingTerrain};
        recordEvents();
    }

    [[nodiscard]] Tile & tile(int row) const
    {
        Tile * ground = mapTile(session->map, 10, row);
        REQUIRE(ground);
        return *ground;
    }

    bool takesCover()
    {
        REQUIRE(giveAiOrder(*game) == BattleActivityResult::Stop);
        REQUIRE(session->selected == 1);
        const bool moving = std::ranges::contains(
            events, Event{battle_event::RouteTraced{.site = "rank_move:1", .unitIndex = 1, .x = 10, .y = 13}});
        REQUIRE((moving || target->entrenching));
        return moving;
    }

    void hold(int owner) const
    {
        session->quickBattleRegion.objectiveCount = 1;
        session->quickBattleRegion.objectives.front() = {22, 14};
        session->objectiveOwner.front() = owner;
    }

    void crossroads() const
    {
        shooter->flags |= unit_flag::destroyed;
        target->movementPoints = 2;
        for (int row = 10; row <= 18; row++)
        {
            tile(row) = {};
        }
        session->quickBattleRegion.objectiveCount = 2;
        session->quickBattleRegion.objectives.front() = {10, 11};
        session->quickBattleRegion.objectives.at(1) = {10, 17};
        session->objectiveOwner.fill(-1);
    }

    void expectAdvance(int row)
    {
        REQUIRE(giveAiOrder(*game) == BattleActivityResult::Stop);
        CHECK(std::ranges::contains(
            events, Event{battle_event::RouteTraced{.site = "rank_move:1", .unitIndex = 1, .x = 10, .y = row}}));
    }
};

} // namespace

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_StopTheSouthernSightFanOneRowShortOfMaximumRange", "[battle][ai]")
{
    const auto range = GENERATE(as<uint8_t>{}, 3, 4, 5);
    CAPTURE(range);
    gun.range = range;
    CHECK(takesCover() == (range != 4));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_IgnoreDestroyedEnemies", "[battle][ai]")
{
    shooter->flags |= unit_flag::destroyed;
    CHECK(takesCover());
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_IgnoreDisabledEmptyAndBarrageWeaponSlotsWhileSeekingCover", "[battle][ai]")
{
    enum class WeaponSlotState : uint8_t
    {
        Disabled,
        Empty,
        Barrage,
    };
    const auto state = GENERATE(WeaponSlotState::Disabled, WeaponSlotState::Empty, WeaponSlotState::Barrage);
    CAPTURE(state);
    if (state == WeaponSlotState::Disabled)
    {
        shooter->flags |= unit_flag::multipleHits;
        shooter->disabledWeaponSlotsAndDrive = 1;
    }
    else if (state == WeaponSlotState::Empty)
    {
        type.weapons.front() = -2;
    }
    else
    {
        gun.flags = weapon_flag::indirectClass;
    }
    CHECK(takesCover());
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_StayInsideTheEnemyGunsMinimumRange", "[battle][ai]")
{
    gun.flags = weapon_flag::minimumRange;
    gun.range = 12;
    shooter->position = {.x = 10, .y = 15};
    CHECK_FALSE(takesCover());
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_OnlyRiskTheBuilding_If_ItsCoverOffsetsExposure", "[battle][ai]")
{
    const auto cost = GENERATE(as<int16_t>{}, 1, 2, 3);
    CAPTURE(cost);
    type.cost = cost;
    CHECK(takesCover() == (cost < 3));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_WrapTheEnemyWeightAfterTheVisitedBit", "[battle][ai]")
{
    const auto cost = GENERATE(as<int16_t>{}, 127, 128, 129, 255, 256, 257, 258, 259);
    CAPTURE(cost);
    type.cost = cost;
    CHECK(takesCover() == ((cost >= 256) && (cost <= 258)));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_SeePastTheRidgeOnly_If_ItsShadowReachesGroundLevel", "[battle][ai]")
{
    const auto elevation = GENERATE(as<uint16_t>{}, 0, 16, 32, 48);
    CAPTURE(elevation);
    tile(10).flags = elevation;
    tile(11).flags = 16;
    CHECK(takesCover() == (elevation != 32));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_SkipEntrenchingAtTheFailedPositionScore", "[battle][ai]")
{
    // Only one of the three friendly positions is exposed. Cover and two nearby allies are worth 39.
    const auto cost = GENERATE(as<int16_t>{}, 11, 12, 14, 15);
    CAPTURE(cost);
    type.cost = cost;
    gun.range = 2;
    tile(14).terrain = board::difficultTerrain;
    tile(13).sealed = true;
    add(foe, 1, {.x = 10, .y = 8}).flags |= unit_flag::done;
    add(foe, 1, {.x = 10, .y = 7}).flags |= unit_flag::done;
    REQUIRE(giveAiOrder(*game) == BattleActivityResult::Stop);
    REQUIRE(session->selected == 1);
    CHECK(target->entrenching == (cost == 11 || cost == 15));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_AverageOwnTiles", "[battle][ai]")
{
    const auto cost = GENERATE(as<int16_t>{}, 31, 32, 33);
    CAPTURE(cost);
    type.cost = cost;
    const Weapon longGun{.range = 5, .rateOfFire = 1};
    UnitType heavy = type;
    heavy.cost = 30;
    UnitType light = heavy;
    light.cost = 10;
    light.weapon.front() = &longGun;
    add(heavy, 0, {.x = 10, .y = 18});
    add(light, 0, {.x = 10, .y = 0});
    add(foe, 1, {.x = 10, .y = 4}).flags |= unit_flag::done;
    CHECK(takesCover() == (cost <= 32));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_AdvanceUnderFireToRecoverAnEnemyObjective", "[battle][ai]")
{
    const int owner = GENERATE(-1, 0, 1);
    CAPTURE(owner);
    hold(owner);
    CHECK(takesCover() == (owner == 0));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_LeaveExposedGroundWhileHoldingAnObjective", "[battle][ai]")
{
    const int owner = GENERATE(-1, 0, 1);
    CAPTURE(owner);
    shooter->position.y = 18;
    hold(owner);
    CHECK(takesCover() == (owner == 1));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_CountTheFirstOccupiedCompanyInASparseRoster", "[battle][ai]")
{
    const bool restored = GENERATE(false, true);
    CAPTURE(restored);
    session->restored = restored;
    session->armies.front().roster.mask = 8;
    session->armies.front().company.front() = 3;
    CHECK(takesCover() == restored);
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_UseTheFirstCampaignCompanyRegardlessOfTheQuickBattleRoster", "[battle][ai]")
{
    const int company = GENERATE(0, 3);
    CAPTURE(company);
    session->flags = 0;
    session->armies.front().roster.mask = 8;
    session->armies.front().company.front() = static_cast<uint8_t>(company);
    CHECK(takesCover() == (company == 3));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_CountOnlyTheFirstFriendlyCompanyWhileComparingExposure", "[battle][ai]")
{
    const int company = GENERATE(0, 1);
    CAPTURE(company);
    session->armies.at(1).companies = 2;
    session->armies.at(1).company.at(1) = static_cast<uint8_t>(company);
    Unit & ally = add(foe, 1, {.x = 10, .y = 7});
    ally.detachment = 1;
    ally.flags |= unit_flag::done;
    CHECK(takesCover() == (company == 0));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_IgnoreInactiveOrRoutedAlliesWhileComparingExposure", "[battle][ai]")
{
    const auto flags = GENERATE(unit_flag::routed, unit_flag::embarked, unit_flag::destroyed);
    CAPTURE(flags);
    add(foe, 1, {.x = 10, .y = 7}).flags = unit_flag::done | flags;
    CHECK_FALSE(takesCover());
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_UseTheLastObjective_If_TwoRoutesCostTheSame", "[battle][ai]")
{
    const bool reverse = GENERATE(false, true);
    CAPTURE(reverse);
    crossroads();
    auto & objectives = session->quickBattleRegion.objectives;
    if (reverse)
    {
        std::swap(objectives.front(), objectives.at(1));
    }
    expectAdvance(reverse ? 13 : 15);
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_PreferTheCheaperRouteBetweenNeutralObjectives", "[battle][ai]")
{
    const int row = GENERATE(11, 17);
    CAPTURE(row);
    crossroads();
    tile(row).terrain = board::roadTerrain;
    expectAdvance(row == 11 ? 13 : 15);
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_BypassAnUnreachableObjective", "[battle][ai]")
{
    crossroads();
    tile(16).sealed = true;
    expectAdvance(13);
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_LeaveANearbyFriendlyObjectiveForAnUnclaimedOne", "[battle][ai]")
{
    crossroads();
    session->objectiveOwner.at(1) = 1;
    session->quickBattleRegion.objectives.at(1) = {10, 16};
    expectAdvance(13);
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_StayOnTheShortRoute_If_TheOtherObjectiveIsTwiceAsFar", "[battle][ai]")
{
    crossroads();
    session->quickBattleRegion.objectives.front() = {10, 10};
    session->quickBattleRegion.objectives.at(1) = {10, 16};
    expectAdvance(15);
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_ReconsiderOpenGround_If_TwoDistantObjectivesAreHeld", "[battle][ai]")
{
    const int count = GENERATE(1, 2);
    CAPTURE(count);
    shooter->flags |= unit_flag::destroyed;
    tile(13) = {};
    hold(1);
    session->quickBattleRegion.objectiveCount = static_cast<uint32_t>(count);
    session->quickBattleRegion.objectives.at(1) = {0, 0};
    session->objectiveOwner.at(1) = 1;
    CHECK(takesCover() == (count == 2));
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_AdvanceInlandFromTheNorthernStripWhileHoldingBothObjectives", "[battle][ai]")
{
    session->scenario = 0x1400;
    shooter->flags |= unit_flag::destroyed;
    target->position.y = 15;
    target->route.goal = target->position;
    tile(13).sealed = tile(14).sealed = true;
    tile(16) = {};
    tile(15) = {};
    hold(1);
    session->quickBattleRegion.objectiveCount = 2;
    session->quickBattleRegion.objectives.at(1) = {0, 0};
    session->objectiveOwner.at(1) = 1;
    expectAdvance(16);
}

TEST_CASE_METHOD(Threat, "GiveAiOrder_Should_IgnoreRoutedNeighboursWhileSpacingAFormation", "[battle][ai]")
{
    shooter->flags |= unit_flag::destroyed;
    const bool routed = GENERATE(false, true);
    CAPTURE(routed);
    Unit & neighbour = add(foe, 1, {.x = 10, .y = 12});
    neighbour.flags = unit_flag::done | (routed ? unit_flag::routed : 0U);
    CHECK(takesCover() == routed);
}
