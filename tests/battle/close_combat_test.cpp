#include "fl/battle.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>

namespace
{

struct CloseCombat : test_support::Skirmish
{
    CloseCombat()
    {
        target->position = {.x = 10, .y = 11};
        shooter->position.facing = board::standing(4);
        target->position.facing = board::standing(0);
        shooter->flags |= 1U;
        target->flags |= 1U;
        shooter->target = 1;
        shooter->movement = 4;
        battle->no_selection = true;

        for (auto & poses : art->closeCombat.front())
        {
            poses.front().count = 1;
            poses.front().duration = 10;
        }
    }

    void fight()
    {
        startCloseCombat(game.get(), shooter);
        shooter->recoil_pending = target->recoil_pending = false;
        advanceCloseCombat(game.get(), 1000);
    }
};

bool lost(const Unit & unit)
{
    return (unit.flags & unit_flag::destroyed) != 0U;
}

} // namespace

TEST_CASE_METHOD(CloseCombat, "StartCloseCombat_Should_TurnFirst_If_DefenderFacesAway", "[battle][close-combat]")
{
    target->position.facing = board::standing(4);
    startCloseCombat(game.get(), shooter);
    CHECK((battle->pending == field_action::turnToContact));
}

TEST_CASE_METHOD(CloseCombat, "StartCloseCombat_Should_GiveUp_If_TargetIsGone", "[battle][close-combat]")
{
    target->flags |= unit_flag::destroyed;
    startCloseCombat(game.get(), shooter);
    CHECK((battle->pending == field_action::idle));
}

TEST_CASE_METHOD(CloseCombat, "StartCloseCombat_Should_SpendMovement", "[battle][close-combat]")
{
    startCloseCombat(game.get(), shooter);
    CHECK(shooter->movement == 0);
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_DestroyDefender_If_AttackerIsFarStronger", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    fight();
    CHECK((lost(*target) && !lost(*shooter)));
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_DestroyAttacker_If_DefenderIsFarStronger", "[battle][close-combat]")
{
    foe.closeAssaultFactor = 20;
    fight();
    CHECK((lost(*shooter) && !lost(*target)));
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_CountEngagements", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    fight();
    CHECK(shooter->engagements == 1);
}

TEST_CASE_METHOD(CloseCombat, "AdvanceCloseCombat_Should_WaitForAttack", "[battle][close-combat]")
{
    type.closeAssaultFactor = 20;
    startCloseCombat(game.get(), shooter);
    advanceCloseCombat(game.get(), 1000);
    CHECK_FALSE(lost(*target));
}
