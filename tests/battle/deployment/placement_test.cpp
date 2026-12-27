#include "battle/deployment/placement.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

// One objective, held by the Imperials.
struct Objective
{
    std::unique_ptr<Battlefield> battlefield = std::make_unique<Battlefield>();

    Objective()
    {
        battlefield->flags = session_flag::quickBattle;
        battlefield->skirmish.objectiveCount = 1;
        battlefield->skirmish.objectives.front() = {20, 20};
        battlefield->objectiveOwner.front() = 0;
    }

    [[nodiscard]] int score(int side, int distance, OwnObjectives own) const
    {
        return objectiveScore(*battlefield, side, {.x = 20, .y = 20 + distance}, own) / placement_rules::positionWeight;
    }
};

} // namespace

TEST_CASE_METHOD(Objective, "ObjectiveScore_Should_RiseNearEnemyObjective", "[battle][deployment]")
{
    CHECK(score(1, 16, OwnObjectives::CountLess) == 0);
    CHECK(score(1, 15, OwnObjectives::CountLess) == 1);
    CHECK(score(1, 10, OwnObjectives::CountLess) == 2);
    CHECK(score(1, 5, OwnObjectives::CountLess) == 3);
}

TEST_CASE_METHOD(Objective, "ObjectiveScore_Should_CountOwnObjectiveOnlyNearby_If_ItCountsLess", "[battle][deployment]")
{
    CHECK(score(0, 10, OwnObjectives::CountLess) == 0);
    CHECK(score(0, 5, OwnObjectives::CountLess) == 1);
    CHECK(score(0, 5, OwnObjectives::CountFully) == 3);
}

TEST_CASE("TerrainScore_Should_PreferBuildings", "[battle][deployment]")
{
    CHECK(terrainScore(Cell{.terrain = board::buildingTerrain}) == placement_rules::terrainBonus);
    CHECK(terrainScore(Cell{}) == 0);
}
