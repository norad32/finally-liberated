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
    const auto match = std::make_unique<MatchState>();
    match->army_count = 3;
    CHECK(nextArmy(*match, 1) == 2);
    CHECK(nextArmy(*match, 2) == 0);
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

namespace
{

// The human leads the first army. An ally and two enemies belong to the computer.
struct FourArmies : TwoArmies
{
    FourArmies()
    {
        match->army_count = 4;
        match->armies.at(2) = {.points = 150, .faction = faction_id::imperial};
        match->armies.at(3) = {.points = 100, .faction = faction_id::ork};
    }
};

} // namespace

TEST_CASE("PreviousArmy_Should_ReturnToLastArmy_If_FirstArmyMoves", "[battle][army]")
{
    const auto match = std::make_unique<MatchState>();
    match->army_count = 3;
    CHECK(previousArmy(*match, 0) == 2);
}

TEST_CASE_METHOD(FourArmies, "FirstHuman_Should_SkipComputerArmies", "[battle][army]")
{
    setOnlyHuman(*match, 2);
    CHECK(firstHuman(*match) == 2);
}

TEST_CASE_METHOD(FourArmies, "NextHuman_Should_SkipComputerArmies", "[battle][army]")
{
    match->armies.at(3).human = true;
    CHECK(nextHuman(*match, 0) == 3);
}

TEST_CASE_METHOD(FourArmies, "NextHuman_Should_ReturnArmyCount_If_NoHumanFollows", "[battle][army]")
{
    CHECK(nextHuman(*match, 0) == 4);
}

TEST_CASE_METHOD(FourArmies, "Defends_Should_BeTrueOnlyForEnemiesOfFirstArmy", "[battle][army]")
{
    CHECK(defends(*match, 1));
    CHECK_FALSE(defends(*match, 2));
}

TEST_CASE_METHOD(FourArmies, "TeamMask_Should_HoldArmyAndItsAllies", "[battle][army]")
{
    CHECK(teamMask(*match, 0) == 0b0101U);
    CHECK(teamMask(*match, 3) == 0b1010U);
}

TEST_CASE_METHOD(FourArmies, "TeamMask_Should_IgnoreUnusedArmies", "[battle][army]")
{
    match->army_count = 2;
    CHECK(teamMask(*match, 0) == 0b0001U);
}

TEST_CASE_METHOD(FourArmies, "IsContested_Should_BeTrue_If_OnlyOneAllyIsOut", "[battle][army]")
{
    match->armies.front().points = 0;
    CHECK(isContested(*match));
}
