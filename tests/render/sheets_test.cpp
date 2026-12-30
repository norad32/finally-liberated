#include "fl/battle/timing.hpp"
#include "fl/game.hpp"
#include "support/battle_files.hpp"
#include "support/sprite_files.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace
{

struct Deployment : test_support::SpriteFiles
{
    Deployment()
    {
        game->session.count = 1;
        game->session.units.front().unitType = &type;
    }

    static std::string idleSet(uint32_t count, int16_t duration = 10)
    {
        std::vector<test_support::Action> idle;
        idle.reserve(count);

        for (uint32_t i = 0; i < count; i++)
        {
            idle.push_back({.key = i, .steps = {{.duration = duration}}});
        }

        return test_support::actionSet(idle);
    }

    void directions(uint32_t count, int16_t duration = 10) const
    {
        write("set.muk",
              test_support::archive({
                  {"set0001.bin", idleSet(count, duration)},
                  {"set0893.bin", test_support::actionSet({{.key = 0, .steps = {{}}}})},
              }));
    }
};

} // namespace

TEST_CASE_METHOD(Deployment, "LoadSprites_Should_LoadAllFacingsFromOneSheet", "[render][sheets]")
{
    directions(8);
    CHECK(loadSprites(game.get()));
}

TEST_CASE_METHOD(test_support::BattleFiles, "LoadWalk_Should_KeepTheShortDownhillCycleOfABike", "[render][sheets]")
{
    writeBikeSprites();
    auto game = std::make_unique<Game>();
    game->root = root.c_str();
    UnitType type{.key = 3, .flags = 0x80};
    DetachmentCard card{.count = 1, .unitTypes = {&type}};
    auto & session = game->session;
    session.battle = std::make_unique<Battle>();
    session.armyCount = session.count = 1;
    session.armies.front().human = true;
    session.armies.front().cards.front() = &card;
    session.units.front().unitType = &type;
    REQUIRE(loadWalk(game.get()));
    const auto & downhill = walkingSteps(*session.units.front().timing, 0x400b);
    REQUIRE(downhill.count == 1);
    CHECK(downhill.steps.front().ms == 20);
    CHECK(downhill.steps.front().dy == 1);
}

TEST_CASE_METHOD(Deployment, "LoadSprites_Should_DeployUnit_If_OnlyItsMarkerIsArchived", "[render][sheets]")
{
    REQUIRE(std::filesystem::create_directory(root / "set"));
    write("set/set0001.bin", idleSet(8));
    write("set.muk", test_support::archive({{"set0893.bin", test_support::actionSet({{.key = 0, .steps = {{}}}})}}));
    CHECK(loadSprites(game.get()));
}

TEST_CASE_METHOD(Deployment, "LoadSprites_Should_RejectIncompleteDirectionalSet", "[render][sheets]")
{
    directions(7);
    CHECK_FALSE(loadSprites(game.get()));
}

TEST_CASE_METHOD(Deployment, "LoadSprites_Should_RejectZeroDurationIdleFrame", "[render][sheets]")
{
    directions(8, 0);
    CHECK_FALSE(loadSprites(game.get()));
}

TEST_CASE_METHOD(Deployment, "LoadSprites_Should_SkipOtherArmy_If_StartingHotseatDeployment", "[render][sheets]")
{
    game->session.armies.at(1).human = true;
    game->session.units.front().armyIndex = 1;
    directions(7);
    CHECK(loadSprites(game.get()));
}

TEST_CASE_METHOD(Deployment, "LoadSprites_Should_RequireOtherArmy_If_RestoringHotseat", "[render][sheets]")
{
    game->session.armies.at(1).human = true;
    game->session.restored = true;
    game->session.units.front().armyIndex = 1;
    directions(7);
    CHECK_FALSE(loadSprites(game.get()));
}
