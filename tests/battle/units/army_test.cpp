#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

struct TwoArmies
{
    std::unique_ptr<Battlefield> battlefield = std::make_unique<Battlefield>();

    TwoArmies()
    {
        battlefield->armies.front() = {.moraleScore = 300, .armyType = army_type::imperial};
        battlefield->armies.at(1) = {.moraleScore = 200, .armyType = army_type::ork};
    }
};

} // namespace

TEST_CASE("IsHuman_Should_BeTrueOnlyForFirstArmy_If_MatchIsNew", "[battle][army]")
{
    const auto battlefield = std::make_unique<Battlefield>();
    CHECK(isHuman(*battlefield, 0));
    CHECK_FALSE(isHuman(*battlefield, 1));
}

TEST_CASE("SetOnlyHuman_Should_HandOtherArmiesToAi", "[battle][army]")
{
    const auto battlefield = std::make_unique<Battlefield>();
    setOnlyHuman(*battlefield, 1);
    CHECK_FALSE(isHuman(*battlefield, 0));
    CHECK(isHuman(*battlefield, 1));
}

TEST_CASE("IsHotseat_Should_BeFalse_If_OneHumanPlays", "[battle][army]")
{
    const auto battlefield = std::make_unique<Battlefield>();
    CHECK_FALSE(isHotseat(*battlefield));
}

TEST_CASE("IsHotseat_Should_BeTrue_If_HumansAreNotNeighbours", "[battle][army]")
{
    const auto battlefield = std::make_unique<Battlefield>();
    battlefield->armies.at(3).human = true;
    CHECK(isHotseat(*battlefield));
}

TEST_CASE_METHOD(TwoArmies, "Hostile_Should_BeTrue_If_ArmyTypesDiffer", "[battle][army]")
{
    CHECK(hostile(*battlefield, 0, 1));
}

TEST_CASE_METHOD(TwoArmies, "Hostile_Should_BeFalse_If_ArmiesShareArmyType", "[battle][army]")
{
    battlefield->armies.at(2).armyType = army_type::ork;
    CHECK_FALSE(hostile(*battlefield, 1, 2));
}

TEST_CASE("NextArmy_Should_ReturnToFirstArmy_If_LastArmyIsDone", "[battle][army]")
{
    const auto battlefield = std::make_unique<Battlefield>();
    battlefield->armyCount = 3;
    CHECK(nextArmy(*battlefield, 1) == 2);
    CHECK(nextArmy(*battlefield, 2) == 0);
}

TEST_CASE_METHOD(TwoArmies, "SideMoraleScore_Should_IgnoreEnemies", "[battle][army]")
{
    CHECK(sideMoraleScore(*battlefield, 0) == 300);
}

TEST_CASE_METHOD(TwoArmies, "SideMoraleScore_Should_IncludeAllies", "[battle][army]")
{
    battlefield->armies.at(1).armyType = army_type::imperial;
    CHECK(sideMoraleScore(*battlefield, 0) == 500);
}

TEST_CASE_METHOD(TwoArmies, "IsContested_Should_BeTrue_If_BothSidesHaveMorale", "[battle][army]")
{
    CHECK(isContested(*battlefield));
}

TEST_CASE_METHOD(TwoArmies, "IsContested_Should_BeFalse_If_OneSideIsOut", "[battle][army]")
{
    battlefield->armies.at(1).moraleScore = 0;
    CHECK_FALSE(isContested(*battlefield));
}

namespace
{

// The human leads the first army. An ally and two enemies belong to the computer.
struct FourArmies : TwoArmies
{
    FourArmies()
    {
        battlefield->armyCount = 4;
        battlefield->armies.at(2) = {.moraleScore = 150, .armyType = army_type::imperial};
        battlefield->armies.at(3) = {.moraleScore = 100, .armyType = army_type::ork};
    }
};

} // namespace

TEST_CASE("PreviousArmy_Should_ReturnToLastArmy_If_FirstArmyMoves", "[battle][army]")
{
    const auto battlefield = std::make_unique<Battlefield>();
    battlefield->armyCount = 3;
    CHECK(previousArmy(*battlefield, 0) == 2);
}

TEST_CASE_METHOD(FourArmies, "FirstHuman_Should_SkipComputerArmies", "[battle][army]")
{
    setOnlyHuman(*battlefield, 2);
    CHECK(firstHuman(*battlefield) == 2);
}

TEST_CASE_METHOD(FourArmies, "NextHuman_Should_SkipComputerArmies", "[battle][army]")
{
    battlefield->armies.at(3).human = true;
    CHECK(nextHuman(*battlefield, 0) == 3);
}

TEST_CASE_METHOD(FourArmies, "NextHuman_Should_ReturnArmyCount_If_NoHumanFollows", "[battle][army]")
{
    CHECK(nextHuman(*battlefield, 0) == 4);
}

TEST_CASE_METHOD(FourArmies, "Defends_Should_BeTrueOnlyForEnemiesOfFirstArmy", "[battle][army]")
{
    CHECK(defends(*battlefield, 1));
    CHECK_FALSE(defends(*battlefield, 2));
}

TEST_CASE_METHOD(FourArmies, "SideMask_Should_HoldArmyAndItsAllies", "[battle][army]")
{
    CHECK(sideMask(*battlefield, 0) == 0b0101U);
    CHECK(sideMask(*battlefield, 3) == 0b1010U);
}

TEST_CASE_METHOD(FourArmies, "SideMask_Should_IgnoreUnusedArmies", "[battle][army]")
{
    battlefield->armyCount = 2;
    CHECK(sideMask(*battlefield, 0) == 0b0001U);
}

TEST_CASE_METHOD(FourArmies, "IsContested_Should_BeTrue_If_OnlyOneAllyIsOut", "[battle][army]")
{
    battlefield->armies.front().moraleScore = 0;
    CHECK(isContested(*battlefield));
}
