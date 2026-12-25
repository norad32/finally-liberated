#include "fl/game.hpp"
#include "support/campaign_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string>

namespace
{

struct MarchSave : test_support::CampaignSave
{
    // Stop at the first enemy draw: one region prefix, no regiment data.
    // The public random observer distinguishes a rejected header from a
    // valid one followed by a truncated region.
    [[nodiscard]] bool reachesEnemyDraw(std::string data) const
    {
        data.resize(2339);
        data.append(96, '\0');
        data.push_back(1);
        write("1.dat", data);
        static bool observed;
        observed = false;
        game->rng.observe = [](const char *, uint32_t, uint32_t, int) { observed = true; };
        REQUIRE_FALSE(loadSlot(game.get(), 1));
        game->rng.observe = nullptr;
        return observed;
    }
};

} // namespace

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_AllowMarchWithoutPreviousConquest", "[io][save][campaign]")
{
    CHECK(reachesEnemyDraw(autosave()));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_RejectMarchBeforeEnemyDraw_If_UnlockIsNotBoolean", "[io][save][campaign]")
{
    auto data = autosave();
    data.at(2055) = 2;
    CHECK_FALSE(reachesEnemyDraw(data));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_RejectMarchBeforeEnemyDraw_If_StrengthIsWrong", "[io][save][campaign]")
{
    auto data = autosave();
    data.at(2059) = 99;
    CHECK_FALSE(reachesEnemyDraw(data));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_RejectMarchBeforeEnemyDraw_If_SceneIsPending", "[io][save][campaign]")
{
    session.scenes_requested = 1;
    CHECK_FALSE(reachesEnemyDraw(autosave()));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_RejectMarchBeforeEnemyDraw_If_PathIsOutsideMapDirectory", "[io][save][campaign]")
{
    auto data = autosave();
    data.at(2070) = '/';
    CHECK_FALSE(reachesEnemyDraw(data));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_RejectMarchBeforeEnemyDraw_If_OutcomeHasReservedBits", "[io][save][campaign]")
{
    auto data = autosave();
    data.at(2066) = 1;
    CHECK_FALSE(reachesEnemyDraw(data));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_RejectMarchBeforeEnemyDraw_If_VictoryIsMissing", "[io][save][campaign]")
{
    session.victory = false;
    CHECK_FALSE(reachesEnemyDraw(autosave()));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_AllowLeaderLoss_If_AttackingAfterFirstReinforcement", "[io][save][campaign]")
{
    session.stage = 6;
    session.force_count = 3;
    session.regions.front().retained_count = 1;
    session.no_leader = true;
    CHECK(reachesEnemyDraw(autosave()));
}

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_RejectMissingLeader_If_AttackingBeforeFirstReinforcement", "[io][save][campaign]")
{
    session.stage = 4;
    session.force_count = 2;
    session.regions.front().retained_count = 1;
    session.no_leader = true;
    CHECK_FALSE(reachesEnemyDraw(autosave()));
}
