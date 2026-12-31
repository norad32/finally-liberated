#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/render/sprites.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct SavedTitan : test_support::EditedBattle
{
    SavedTitan()
    {
        type.flags = 0x70U;
        type.hits = 4;
        type.shields = 2;
        for (auto & unit : game->session.allUnits())
        {
            unit.flags |= unit_flag::multipleHits | unit_flag::titan;
            unit.pages.front() = 1;
            unit.shields = 2;
        }
    }
};

struct EquipmentSave : test_support::BattleSave
{
    const Weapon gun{.key = 1070};
    UnitType type{.key = 101, .weapons = {-2, 1070}, .flags = 0x70U, .count = 2, .weapon = {nullptr, &gun}};
    const DetachmentCard card{.key = 123, .count = 1, .unitTypes = {&type}};
    Unit & unit = game->session.units.front();

    EquipmentSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 1;
        session.count = 1;
        unit.unitType = &type;
        unit.armyIndex = 1;
        unit.flags = unit_flag::multipleHits | unit_flag::titan;
        unit.weaponSlots = type.weapon;
    }

    [[nodiscard]] std::string savedEquipment() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // One detachment and one unit, followed by selection and empty field and loss lists.
        constexpr size_t equipmentStart = 6693 + 42 + 56;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= equipmentStart + tailBytes);
        return data.substr(equipmentStart, data.size() - equipmentStart - tailBytes);
    }
};

struct ImpactSave : EquipmentSave
{
    UnitTiming timing;

    ImpactSave()
    {
        type.flags = 0x60U;
        type.hits = 5;
        unit.flags = unit_flag::multipleHits;
        unit.timing = &timing;
        unit.hitsTaken = 2;
        game->screen = Screen::Battle;
        auto & battle = *game->session.battle;
        battle.speed = 1;
        battle.reacting = true;
        game->session.battleView->hull_smoke.front().duration = 100;
        game->session.battleView->shieldArt.front().front().duration = 100;
        game->timers.schedule(battle.animation, &battle, 10, 0);
    }

    void resolveShot(combat::ImpactResult result) const
    {
        auto & battle = *game->session.battle;
        battle.shotCount = 1;
        battle.shots.front() = {.weapon = &gun, .flight = {.remaining = 10, .sheet = -1}};
        battle.shots.front().land(result);
        advanceProjectiles(*game, 10);
    }
};

} // namespace

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectWrongShieldCapacity", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).equipment->shields = 3; }, "3 shields");
}

TEST_CASE_METHOD(SavedTitan, "SaveSlot_Should_KeepRemainingShieldsAndDamageOnResave", "[io][save][equipment]")
{
    auto & unit = game->session.units.front();
    unit.shieldsDown = 1;
    unit.hitsTaken = 3;
    saveAndExit();
    REQUIRE(loadSlot(game.get(), 2));
    CHECK(unit.shieldsDown == 1);
    CHECK(unit.hitsTaken == 3);
    CHECK(resave() == read("2.dat"));
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RestoreFirstActiveDamageLayerForMarkedWeapon", "[io][save][equipment]")
{
    type.count = 2;
    type.weapons = {-2, -2};
    type.damage.at(1) = 0x03000100;
    type.damage.at(2) = 0x04010000;
    type.damage.at(3) = 0x05010100;
    type.damage.at(4) = 0x06010100;
    const auto loaded = load([](auto & battle) { unitOf(battle, 0).equipment->markedWeaponSlotsAndDrive = 2; });
    REQUIRE(loaded);
    CHECK(game->session.units.front().damagedSystems == (1U << 5));
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_KeepWeaponDamageWithoutMatchingSpriteLayer", "[io][save][equipment]")
{
    type.flags |= unit_type_flag::hasOptionalWeapons;
    type.count = 1;
    type.weapons.front() = -2;
    REQUIRE(load([](auto & battle) { unitOf(battle, 0).equipment->markedWeaponSlotsAndDrive = 1; }));
    const auto & titan = game->session.units.front();
    CHECK(titan.markedWeaponSlotsAndDrive == 1);
    CHECK(titan.damagedSystems == 0);
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_IdentifyMissingOptionalWeapon", "[io][save][equipment]")
{
    type.flags |= unit_type_flag::hasOptionalWeapons;
    type.count = 1;
    type.weapons.front() = -1;
    const auto loaded = load([](auto & battle) { unitOf(battle, 0).titan->weapons.front() = 999; });
    checkFailure(loaded, "unknown weapon 999", LoadFailure::ContentMissing);
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectWrongSpritePageForOptionalWarhoundWeapon", "[io][save][equipment]")
{
    Weapon gun{.key = 1070, .flags = 0x10000};
    game->catalogue.weapons = &gun;
    game->catalogue.weapon_count = 1;
    type.key = unit_key::warhound;
    type.flags |= unit_type_flag::hasOptionalWeapons;
    type.count = 1;
    type.weapons.front() = -1;
    checkDamage(
        [](auto & battle)
        {
            auto & titan = unitOf(battle, 0).titan.value();
            titan.weapons.front() = 1070;
            titan.pages.at(2) = 3570; // The page for weapon 1045.
        },
        "equipment of unit type 1500");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectShieldRollOutsideOneDie", "[io][save][equipment]")
{
    type.shields = 0xfe; // Two shields plus one die.
    const uint8_t shields = GENERATE(2, 9);
    CAPTURE(shields);
    checkDamage([shields](auto & battle) { unitOf(battle, 0).equipment->shields = shields; }, "shields for unit type");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_KeepRolledShieldsAtBothLimits", "[io][save][equipment]")
{
    type.shields = 0xfe;
    const auto loaded = load(
        [](auto & battle)
        {
            unitOf(battle, 0).equipment->shields = 3;
            unitOf(battle, 1).equipment->shields = 8;
        });
    REQUIRE(loaded);
    CHECK(game->session.units.front().shields == 3);
    CHECK(game->session.units.at(1).shields == 8);
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectMoreLostShieldsThanCapacity", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).equipment->shieldsDown = 3; }, "3 of 2 shields down");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectLethalDamageOnASurvivingTitan", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).equipment->hitsTaken = 4; }, "damage 4 of 4");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectDamageToMissingWeaponSlot", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).equipment->markedWeaponSlotsAndDrive = 1; }, "damaged weapons");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectExcessShotsInPrimaryWeaponBank", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).unit.shotsRemaining = 3; }, "shots 0x3");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectSnapFireInOneShotWeaponBank", "[io][save][equipment]")
{
    type.lastBankStarts.front() = 1;
    checkDamage([](auto & battle) { unitOf(battle, 0).unit.snapFireShots = 0x100; }, "snap fire 0x100");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectShotsInMissingWeaponBank", "[io][save][equipment]")
{
    const bool snapFire = GENERATE(false, true);
    checkDamage(
        [snapFire](auto & battle)
        {
            auto & unit = unitOf(battle, 0).unit;
            (snapFire ? unit.snapFireShots : unit.shotsRemaining) = 0x10;
        },
        "shots");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectChangedWeaponQuantity", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).titan->quantity.front() = 1; }, "weapon counts");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectWeaponBeyondLastTitanWeaponSlot", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).titan->weapons.back() = 1070; }, "weapon 1070");
}

TEST_CASE_METHOD(SavedTitan, "LoadSlot_Should_RejectTitanSpritePageThatDoesNotFit", "[io][save][equipment]")
{
    checkDamage([](auto & battle) { unitOf(battle, 0).titan->pages.back() = 32768; }, "equipment");
}

TEST_CASE_METHOD(ImpactSave, "SaveSlot_Should_AccumulateHullDamageAfterPenetratingHit", "[battle][combat][save]")
{
    resolveShot(combat::ImpactResult::Penetrated);
    REQUIRE(pollOnce(game.get(), 750));
    CHECK(savedEquipment().at(2) == 3);
}

TEST_CASE_METHOD(ImpactSave, "SaveSlot_Should_RecordShieldLossWithoutHullDamage_If_HitIsIntercepted", "[battle][combat][save]")
{
    unit.shields = 4;
    unit.shieldsDown = 1;
    resolveShot(combat::ImpactResult::Intercepted);
    REQUIRE(pollOnce(game.get(), 750));
    CHECK(savedEquipment().substr(1, 2) == "\x02\x02"sv);
}

TEST_CASE_METHOD(ImpactSave, "SaveSlot_Should_RejectAutosaveDuringImpactPause", "[battle][combat][save]")
{
    REQUIRE(store());
    resolveShot(combat::ImpactResult::Penetrated);
    REQUIRE(pollOnce(game.get(), 749));
    CHECK_FALSE(isAllowed());
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_OmitTitanOptionalWeapons_If_UnitIsSuperHeavy", "[io][save][equipment]")
{
    type.flags = 0x60U;
    unit.flags = unit_flag::multipleHits;
    unit.shields = 4;
    unit.shieldsDown = 3;
    unit.hitsTaken = 2;
    CHECK(savedEquipment() == "\x04\x03\x02\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_PreserveReservedEquipmentByte", "[io][save][equipment]")
{
    unit.equipmentReserved = 41;
    CHECK(savedEquipment().at(3) == '\x29');
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_KeepDisabledAndMarkedWeaponSlotsSeparate", "[io][save][equipment]")
{
    unit.disabledWeaponSlotsAndDrive = 0x4001;
    unit.markedWeaponSlotsAndDrive = 0x8002;
    CHECK(savedEquipment().substr(4, 4) == "\x01\x40\x02\x80"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_SignExtendTitanWeaponQuantities", "[io][save][equipment]")
{
    type.weaponsInSlot.front() = -2;
    unit.quantity.front() = -2;
    CHECK(savedEquipment().substr(8, 4) == "\xfe\xff\xff\xff"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_WriteSlotWeaponKey", "[io][save][equipment]")
{
    CHECK(savedEquipment().substr(36, 4) == "\x2e\x04\0\0"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_WriteMinusOne_If_TitanWeaponSlotIsEmpty", "[io][save][equipment]")
{
    CHECK(savedEquipment().substr(32, 4) == "\xff\xff\xff\xff"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_WriteZero_If_WeaponSlotIsBeyondDeclaredCount", "[io][save][equipment]")
{
    unit.weaponSlots.at(2) = &gun;
    CHECK(savedEquipment().substr(40, 4) == "\0\0\0\0"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_StoreLastTitanSpritePageAsDword", "[io][save][equipment]")
{
    unit.pages.back() = 0x1234;
    CHECK(savedEquipment().substr(92) == "\x34\x12\0\0"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_AcceptTitan_If_LauncherIsStillFiring", "[io][save][equipment]")
{
    unit.recoil = 0x80;
    CHECK(isAllowed());
}
