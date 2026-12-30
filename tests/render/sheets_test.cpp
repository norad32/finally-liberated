#include "fl/battle/timing.hpp"
#include "fl/game.hpp"
#include "support/battle_files.hpp"
#include "support/sprite_files.hpp"
#include <array>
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
    using test_support::Action;
    using test_support::Step;
    constexpr std::array<int16_t, 8> dx{0, 1, 2, 1, 0, -1, -2, -1};
    constexpr std::array<int16_t, 8> dy{-1, -1, 0, 1, 1, 1, 0, -1};
    constexpr std::array<int16_t, 8> descent{-1, 0, 1, 1, 1, 1, 1, 0};
    std::vector<Action> bike{{.key = 8, .steps = {{}}}};
    for (uint32_t d = 0; d < 8; d++)
    {
        for (const auto base : {0U, 0x20U, 0x200U, 0x400U})
        {
            bike.push_back({.key = base + d, .steps = {{}}});
        }
        const Step level{.dx = dx.at(d), .dy = dy.at(d)};
        const Step horizontal{.dx = dx.at(d)};
        bike.push_back({.key = 16 + d, .steps = {level}});
        if (d % 2 != 0)
        {
            bike.back().steps.push_back(horizontal);
        }
        bike.push_back({.key = 0x4008 + d, .steps = {{.duration = 20, .dx = dx.at(d), .dy = descent.at(d)}}});
        if ((d == 2) || (d == 6))
        {
            bike.back().steps.push_back(horizontal);
        }
    }
    REQUIRE(std::filesystem::create_directory(root / "set"));
    write("set/set0003.bin", test_support::actionSet(bike));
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
