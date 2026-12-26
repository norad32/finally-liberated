#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

namespace
{

constexpr int finalPulse = 5;

struct AreaDamage : test_support::Skirmish
{
    AreaDamage()
    {
        target->flags |= 1U;
        std::ranges::fill(session->map.cells.view(), Cell{.terrain = 1});
    }

    void land(Push push)
    {
        push.weapon = &gun;
        landPush(game.get(), target, &push);
    }

    [[nodiscard]] bool destroyed() const { return (target->flags & unit_flag::destroyed) != 0U; }
};

} // namespace

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_CrushVehicle_If_FinalPulseIsNear", "[battle][area-damage]")
{
    land({.state = finalPulse});
    CHECK(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_CrushWholeSquad_If_FinalPulseIsNear", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->rolls = {1, 1, 1, 1, 1};
    land({.state = finalPulse});
    CHECK(target->rolls == std::array<uint8_t, 5>{});
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_SpareSquad_If_ItKeepsItsFeet", "[battle][area-damage]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->rolls = {1, 1, 1, 1, 1};
    land({.state = 1, .impactRoll = 2});
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(AreaDamage, "LandPush_Should_SpareVehicle_If_ArmourHolds", "[battle][area-damage]")
{
    std::ranges::for_each(foe.armour, [](auto & row) { row.fill(120); });
    land({.state = 1});
    CHECK_FALSE(destroyed());
}
