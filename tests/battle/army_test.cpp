#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/session.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

struct TwoArmies
{
    std::unique_ptr<MatchState> match = std::make_unique<MatchState>();

    TwoArmies()
    {
        match->armies.front() = {.points = 300, .faction = faction_id::imperial};
        match->armies.at(1) = {.points = 200, .faction = faction_id::ork};
    }
};

} // namespace

TEST_CASE("IsHuman_Should_BeTrueOnlyForFirstArmy_If_MatchIsNew", "[battle][army]")
{
    const auto match = std::make_unique<MatchState>();
    CHECK(isHuman(*match, 0));
    CHECK_FALSE(isHuman(*match, 1));
}

TEST_CASE("SetOnlyHuman_Should_HandOtherArmiesToComputer", "[battle][army]")
{
    const auto match = std::make_unique<MatchState>();
    setOnlyHuman(*match, 1);
    CHECK_FALSE(isHuman(*match, 0));
    CHECK(isHuman(*match, 1));
}

TEST_CASE("IsHotseat_Should_BeFalse_If_OneHumanPlays", "[battle][army]")
{
    const auto match = std::make_unique<MatchState>();
    CHECK_FALSE(isHotseat(*match));
}

TEST_CASE("IsHotseat_Should_BeTrue_If_HumansAreNotNeighbours", "[battle][army]")
{
    const auto match = std::make_unique<MatchState>();
    match->armies.at(3).human = true;
    CHECK(isHotseat(*match));
}

TEST_CASE_METHOD(TwoArmies, "Hostile_Should_BeTrue_If_FactionsDiffer", "[battle][army]")
{
    CHECK(hostile(*match, 0, 1));
}

TEST_CASE_METHOD(TwoArmies, "Hostile_Should_BeFalse_If_ArmiesShareFaction", "[battle][army]")
{
    match->armies.at(2).faction = faction_id::ork;
    CHECK_FALSE(hostile(*match, 1, 2));
}

TEST_CASE("NextArmy_Should_ReturnToFirstArmy_If_LastArmyIsDone", "[battle][army]")
{
    CHECK(nextArmy(0) == 1);
    CHECK(nextArmy(1) == 0);
}

TEST_CASE_METHOD(TwoArmies, "TeamPoints_Should_IgnoreEnemies", "[battle][army]")
{
    CHECK(teamPoints(*match, 0) == 300);
}

TEST_CASE_METHOD(TwoArmies, "TeamPoints_Should_IncludeAllies", "[battle][army]")
{
    match->armies.at(1).faction = faction_id::imperial;
    CHECK(teamPoints(*match, 0) == 500);
}

TEST_CASE_METHOD(TwoArmies, "IsContested_Should_BeTrue_If_BothTeamsHavePoints", "[battle][army]")
{
    CHECK(isContested(*match));
}

TEST_CASE_METHOD(TwoArmies, "IsContested_Should_BeFalse_If_OneTeamIsOut", "[battle][army]")
{
    match->armies.at(1).points = 0;
    CHECK_FALSE(isContested(*match));
}
