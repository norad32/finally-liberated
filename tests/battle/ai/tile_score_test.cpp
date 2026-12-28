#include "battle/ai/tile_score.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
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
        battlefield->quickBattleRegion.objectiveCount = 1;
        battlefield->quickBattleRegion.objectives.front() = {20, 20};
        battlefield->objectiveOwner.front() = 0;
    }

    [[nodiscard]] int score(int armyIndex, int distance, OwnObjectives own) const
    {
        return objectiveScore(*battlefield, armyIndex, {.x = 20, .y = 20 + distance}, own) / tile_score::positionWeight;
    }
};

} // namespace

TEST_CASE_METHOD(Objective, "ObjectiveScore_Should_RiseNearEnemyObjective", "[battle][ai]")
{
    CHECK(score(1, 16, OwnObjectives::CountLess) == 0);
    CHECK(score(1, 15, OwnObjectives::CountLess) == 1);
    CHECK(score(1, 10, OwnObjectives::CountLess) == 2);
    CHECK(score(1, 5, OwnObjectives::CountLess) == 3);
}

TEST_CASE_METHOD(Objective, "ObjectiveScore_Should_CountOwnObjectiveOnlyNearby_If_ItCountsLess", "[battle][ai]")
{
    CHECK(score(0, 10, OwnObjectives::CountLess) == 0);
    CHECK(score(0, 5, OwnObjectives::CountLess) == 1);
    CHECK(score(0, 5, OwnObjectives::CountFully) == 3);
}

TEST_CASE("TerrainScore_Should_PreferBuildings", "[battle][ai]")
{
    CHECK(terrainScore(Tile{.terrain = board::buildingTerrain}) == tile_score::terrainBonus);
    CHECK(terrainScore(Tile{}) == 0);
}
