#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/render/sprites.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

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
        session.armies.at(1).slots.front() = 1;
        session.count = 1;
        unit.unitType = &type;
        unit.side = 1;
        unit.flags = unit_flag::shielded | unit_flag::titan;
        unit.mounted = type.weapon;
    }

    [[nodiscard]] std::string savedEquipment() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // One detachment and one unit, followed by selection and empty field and casualty lists.
        constexpr size_t equipmentStart = 6693 + 42 + 56;
        constexpr size_t tailBytes = 24;
        REQUIRE(data.size() >= equipmentStart + tailBytes);
        return data.substr(equipmentStart, data.size() - equipmentStart - tailBytes);
    }
};

struct ImpactSave : EquipmentSave
{
    std::unique_ptr<UnitArt> art = std::make_unique<UnitArt>();

    ImpactSave()
    {
        type.flags = 0x60U;
        type.limit = 5;
        unit.flags = unit_flag::shielded;
        unit.art = art.get();
        unit.damage = 2;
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
        battle.shot_count = 1;
        battle.shots.front() = {.weapon = &gun, .remaining = 10, .sheet = -1};
        battle.shots.front().land(result);
        advanceProjectiles(game.get(), 10);
    }
};

} // namespace

TEST_CASE_METHOD(ImpactSave, "SaveSlot_Should_AccumulateHullDamageAfterPenetratingHit", "[battle][combat][save]")
{
    resolveShot(combat::ImpactResult::Penetrated);
    REQUIRE(pollOnce(game.get(), 750));
    CHECK(savedEquipment().at(2) == 3);
}

TEST_CASE_METHOD(ImpactSave, "SaveSlot_Should_RecordShieldLossWithoutHullDamage_If_HitIsIntercepted", "[battle][combat][save]")
{
    unit.capacity = 4;
    unit.shields_down = 1;
    resolveShot(combat::ImpactResult::Intercepted);
    REQUIRE(pollOnce(game.get(), 750));
    CHECK(savedEquipment().substr(1, 2) == "\x02\x02"sv);
}

TEST_CASE_METHOD(ImpactSave, "SaveSlot_Should_RejectAutosaveDuringImpactPause", "[battle][combat][save]")
{
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    resolveShot(combat::ImpactResult::Penetrated);
    REQUIRE(pollOnce(game.get(), 749));
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_OmitTitanLoadout_If_OnlyShielded", "[io][save][equipment]")
{
    type.flags = 0x60U;
    unit.flags = unit_flag::shielded;
    unit.capacity = 4;
    unit.shields_down = 3;
    unit.damage = 2;
    CHECK(savedEquipment() == "\x04\x03\x02\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_PreserveReservedEquipmentByte", "[io][save][equipment]")
{
    unit.equipment_reserved = 41;
    CHECK(savedEquipment().at(3) == '\x29');
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_KeepDisabledAndMarkedMountsSeparate", "[io][save][equipment]")
{
    unit.disabled_slots = 0x4001;
    unit.marked_slots = 0x8002;
    CHECK(savedEquipment().substr(4, 4) == "\x01\x40\x02\x80"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_SignExtendTitanWeaponQuantities", "[io][save][equipment]")
{
    type.first.front() = -2;
    unit.quantity.front() = -2;
    CHECK(savedEquipment().substr(8, 4) == "\xfe\xff\xff\xff"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_WriteMountedWeaponKey", "[io][save][equipment]")
{
    CHECK(savedEquipment().substr(36, 4) == "\x2e\x04\0\0"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_WriteMinusOne_If_TitanMountIsEmpty", "[io][save][equipment]")
{
    CHECK(savedEquipment().substr(32, 4) == "\xff\xff\xff\xff"sv);
}

TEST_CASE_METHOD(EquipmentSave, "SaveSlot_Should_WriteZero_If_MountIsBeyondDeclaredCount", "[io][save][equipment]")
{
    unit.mounted.at(2) = &gun;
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
    CHECK(saveSlot(game.get(), 0, "Battle"));
}
