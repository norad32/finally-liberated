#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/render/sprites.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>

namespace
{

struct Impact : test_support::Skirmish
{
    UnitType titan{.price = 500, .flags = 0x70U, .limit = 10};

    Impact()
    {
        // Paved ground keeps blasts from leaving craters.
        std::ranges::fill(session->map.cells.view(), Cell{.terrain = 1});
        target->flags |= 1U;
    }

    Projectile & land(Missile missile)
    {
        Projectile & shot = battle->shots.at(battle->shot_count++);
        shot =
            Projectile{.weapon = &gun, .target = 1, .remaining = 1, .cell = target->position, .sheet = -1, .missile = missile};
        return shot;
    }

    void hit(combat::ImpactResult result = combat::ImpactResult::Penetrated)
    {
        land(Missile::None).land(result);
        resolve();
    }

    void resolve() { advanceProjectiles(game.get(), 1); }

    void makeTitan()
    {
        target->unitType = &titan;
        target->flags |= unit_flag::titan | unit_flag::shielded;
    }

    void makeSquad()
    {
        foe.flags = unit_type_flag::infantry;
        target->flags |= unit_flag::squad;
        target->memberDelays = {1, 1, 1, 1, 1};
    }

    [[nodiscard]] int members() const
    {
        return static_cast<int>(std::ranges::count_if(target->memberDelays, [](int n) { return n != 0; }));
    }
    [[nodiscard]] bool destroyed() const { return (target->flags & unit_flag::destroyed) != 0U; }
};

} // namespace

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_DestroyVehicle_If_ShotPenetrates", "[battle][impact]")
{
    hit();
    CHECK(destroyed());
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_KillOneMemberPerHit", "[battle][impact]")
{
    makeSquad();
    auto & shot = land(Missile::None);
    shot.land(combat::ImpactResult::Penetrated);
    shot.hits = 3;
    resolve();
    CHECK(members() == 2);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_LeaveTargetIntact_If_ArmourHolds", "[battle][impact]")
{
    hit(combat::ImpactResult::Stopped);
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_ShakeDetachment_If_ArmourBarelyHolds", "[battle][impact]")
{
    hit(combat::ImpactResult::Stopped);
    CHECK(session->armies.at(1).losses.front() > 0);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_WearDownTitan", "[battle][impact]")
{
    makeTitan();
    hit();
    CHECK((!destroyed() && (target->damage == 1)));
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_DestroyTitan_If_HullIsSpent", "[battle][impact]")
{
    makeTitan();
    target->damage = 9;
    hit();
    CHECK(destroyed());
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_CrashAircraft_If_Destroyed", "[battle][impact]")
{
    art->crash = std::make_unique<CrashArt>();

    for (auto & poses : art->crash->aircraft)
    {
        std::ranges::fill(poses, Pose{.duration = 10});
    }

    target->flags |= unit_flag::aircraft;
    target->altitude = 64;
    hit();
    CHECK((battle->pending == field_action::crashing));
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_DestroyWholeSquad_If_WarpMissileHits", "[battle][impact]")
{
    makeSquad();
    land(Missile::Warp);
    resolve();
    CHECK(members() == 0);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_DamageTitanByPayload_If_WarpMissileHits", "[battle][impact]")
{
    makeTitan();
    land(Missile::Warp).payload = 4;
    resolve();
    CHECK(target->damage == 4);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_IgnoreWreck_If_WarpMissileHits", "[battle][impact]")
{
    target->flags |= unit_flag::destroyed;
    land(Missile::Warp);
    resolve();
    CHECK(battle->fallen_count == 0);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_HopAgain_If_BarrageHasPayload", "[battle][impact]")
{
    land(Missile::Barrage).payload = 2;
    resolve();
    CHECK(((battle->shot_count == 1) && (battle->shots.front().payload == 1)));
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_EndBarrage_If_PayloadIsSpent", "[battle][impact]")
{
    land(Missile::Barrage);
    resolve();
    CHECK(battle->shot_count == 0);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_HitUnitAtCentre_If_ShellLands", "[battle][impact]")
{
    land(Missile::None).area = 10;
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_SpareDistantUnits_If_ShellLands", "[battle][impact]")
{
    land(Missile::None).area = 10;
    resolve();
    CHECK((shooter->flags & unit_flag::destroyed) == 0U);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_KillVictim_If_LiftedUnitFalls", "[battle][impact]")
{
    land(Missile::None).lift = true;
    battle->shots.front().collision = -1;
    resolve();
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_KillUnitBelow_If_LiftedUnitFallsOnIt", "[battle][impact]")
{
    land(Missile::None).lift = true;
    battle->shots.front().collision = 0;
    resolve();
    resolve();
    CHECK((shooter->flags & unit_flag::destroyed) != 0U);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_KillWholeSquadBelow_If_LiftedUnitFallsOnIt", "[battle][impact]")
{
    const UnitType infantry{.price = 100, .flags = unit_type_flag::infantry};
    Unit & squad = add(infantry, 0, target->position);
    squad.flags |= unit_flag::squad;
    squad.memberDelays = {1, 1, 1, 1, 1};
    land(Missile::None).lift = true;
    battle->shots.front().collision = session->unitIndex(&squad);
    resolve();
    resolve();
    CHECK((squad.flags & unit_flag::destroyed) != 0U);
}

TEST_CASE_METHOD(Impact, "AdvanceProjectiles_Should_LeaveWreckWhereFallEnds_If_VehicleIsLifted", "[battle][impact]")
{
    // Two 15-pixel steps cover most of the 32 pixels to the next column.
    target->position = {.x = 9, .y = 14};
    Projectile & lift = land(Missile::None);
    lift.lift = true;
    lift.collision = -1;
    lift.cell = {.x = 10, .y = 14};

    for (int i = 0; (i < 10) && !destroyed(); i++)
    {
        advanceProjectiles(game.get(), 100);
    }

    REQUIRE(battle->fallen_count == 1);
    CHECK(battle->fallen.front().x == (10 * board::tilePixels) - 30);
}

TEST_CASE_METHOD(Impact, "VortexDamage_Should_DestroyEveryoneInside", "[battle][impact]")
{
    makeSquad();
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(members() == 0);
}

TEST_CASE_METHOD(Impact, "VortexDamage_Should_LeaveNoBodies", "[battle][impact]")
{
    makeSquad();
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(battle->fallen_count == 0);
}

TEST_CASE_METHOD(Impact, "VortexDamage_Should_SpareUnitsOutside", "[battle][impact]")
{
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK((shooter->flags & unit_flag::destroyed) == 0U);
}

TEST_CASE_METHOD(Impact, "VortexDamage_Should_WearDownTitan", "[battle][impact]")
{
    makeTitan();
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(((target->damage > 0) && !destroyed()));
}

namespace
{

// A warp missile always rolls on the table of critical hits.
struct Critical : Impact
{
    static constexpr uint32_t permanent = 0x100U;

    Critical()
    {
        makeTitan();
        titan.flags |= 0x100U;
        titan.count = 6;
    }

    void roll(uint32_t entry)
    {
        std::ranges::fill(titan.damage, entry);
        land(Missile::Warp).payload = 1;
        resolve();
    }
};

constexpr unsigned driveDisabled = 0x8000U;

} // namespace

TEST_CASE_METHOD(Critical, "CriticalHit_Should_StopTheDrive", "[battle][damage]")
{
    roll(1U);
    CHECK((target->disabled_slots & driveDisabled) != 0U);
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_PreventRepair_If_DriveDamageIsPermanent", "[battle][damage]")
{
    roll(1U | permanent);
    CHECK((target->marked_slots & driveDisabled) != 0U);
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DisableListedWeapon", "[battle][damage]")
{
    roll(2U | (3U << 16U));
    CHECK(target->disabled_slots == (1U << 3U));
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DestroyTitan_If_ReactorFails", "[battle][damage]")
{
    roll(3U | permanent);
    CHECK(destroyed());
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_ShowDamagedPart_If_WeaponIsLost", "[battle][damage]")
{
    roll(2U | permanent | (3U << 16U) | (2U << 24U));
    CHECK(target->damaged_channels == (1U << 2U));
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DamageHull_If_TableListsNoPart", "[battle][damage]")
{
    roll(0U);
    CHECK(target->damage >= 3);
}

TEST_CASE_METHOD(Critical, "CriticalHit_Should_DoNothingElse_If_TableListsLuckyEscape", "[battle][damage]")
{
    roll(4U);
    CHECK(((target->damage == 1) && (target->disabled_slots == 0U)));
}

TEST_CASE_METHOD(Impact, "VortexDamage_Should_DestroyTitan_If_HullIsSpent", "[battle][impact]")
{
    makeTitan();
    target->damage = 9;
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(destroyed());
}
