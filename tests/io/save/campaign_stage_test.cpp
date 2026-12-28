#include "fl/io/save.hpp"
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

TEST_CASE_METHOD(MarchSave, "LoadSlot_Should_AllowLeaderLoss_If_AttackingAfterFirstReinforcement", "[io][save][campaign]")
{
    session.stage = 6;
    session.forceCount = 3;
    session.regions.front().retainedCount = 1;
    session.no_leader = true;
    CHECK(reachesEnemyDraw(autosave()));
}
