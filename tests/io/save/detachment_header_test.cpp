#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::EditedBattle;

struct DetachmentSave : test_support::BattleSave
{
    const UnitType first{.key = 202, .flags = unit_type_flag::infantry};
    const UnitType second{.key = 101, .flags = unit_type_flag::infantry};
    const DetachmentCard card{.key = 123, .count = 3, .unitTypes = {&first, &second, &first}};

    DetachmentSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 3;
        session.count = 3;
        session.units.front() = {.unitType = &first, .armyIndex = 1, .id = UnitId{0}};
        session.units.at(1) = {.unitType = &first, .armyIndex = 1, .id = UnitId{1}};
        session.units.at(2) = {.unitType = &second, .armyIndex = 1, .id = UnitId{2}};
    }

    [[nodiscard]] std::string savedDetachment() const
    {
        REQUIRE(store());
        // Version 1090, after the empty human roster, two players and one company header.
        return read("0.dat").substr(6693, 42);
    }
};

} // namespace

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectInvalidDetachmentFacing", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.facing = 8; }, "detachment 1: facing 8");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectInvalidLineFormation", "[io][save][detachment]")
{
    const bool rows = GENERATE(false, true);
    checkDamage(
        [rows](auto & battle)
        {
            auto & record = detachmentOf(battle, 0).detachment;
            (rows ? record.rows : record.columns) = 0;
        },
        rows ? "rows 0" : "columns 0");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDetachmentAssignedToOtherArmy", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 1).detachment.armyIndex = 0; }, "detachment 1: army number");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDetachmentSlotOutsideCompany", "[io][save][detachment]")
{
    const int detachmentSlot = GENERATE(0, 5);
    checkDamage([detachmentSlot](auto & battle) { detachmentOf(battle, 0).detachment.detachmentSlot = detachmentSlot; },
                "detachment slot");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDetachmentSlotDifferentFromRoster", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.detachmentSlot = 2; },
                "detachment 123 in detachment slot 2");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDifferentCardInCorrectDetachmentSlot", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.card = 124; }, "detachment 124 in detachment slot 1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectEmptyCardInBattle", "[io][save][detachment]")
{
    cards.back().count = 0;
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.card = 124; }, "detachment 1: its values");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectIncompleteCardInBattle", "[io][save][detachment]")
{
    const auto loaded = loadEdited(
        [this](auto & saved)
        {
            cards.front().count = 2;
            auto & roster = saved.players.front()->companies.front().detachments.front();
            roster.strength = 2;
            roster.live.front() = 0xc0;
            auto & other = saved.players.at(1)->companies.front().detachments.front();
            other = roster;
        });
    checkFailure(loaded, "detachment 1: its values");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDetachmentWithoutCost", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.detachmentCost = 0; }, "detachment 1: its values");
}

TEST_CASE_METHOD(EditedBattle, "CaptureSave_Should_RejectCardWithMissingUnitType", "[io][save][detachment]")
{
    cards.front().unitTypes.front() = nullptr;
    const auto saved = captureSave(*game, 0, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(EditedBattle, "CaptureSave_Should_RejectFiveUnitTypesOnOneCard", "[io][save][detachment]")
{
    std::array<UnitType, 4> extra{};
    auto & card = cards.front();
    card.count = 5;
    for (int i = 1; i < card.count; i++)
    {
        auto & other = extra.at(i - 1);
        other.key = static_cast<int16_t>(i + 1);
        card.unitTypes.at(i) = &other;
    }
    const auto saved = captureSave(*game, 0, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(EditedBattle, "CaptureSave_Should_CountMissingUnitsAgainstCardLimit", "[io][save][detachment]")
{
    game->session.armies.front().missingUnits.front() = 1;
    const auto saved = captureSave(*game, 0, "Battle");
    REQUIRE_FALSE(saved);
    CHECK(saved.error().kind == SaveFailure::NotLoadable);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectNonzeroReservedDetachmentField", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.unused = 1; }, "detachment 1: unused value 1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectNegativeLossCount", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.losses = -1; }, "detachment 1: losses -1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_IdentifyMissingBattleCard", "[io][save][detachment]")
{
    const auto loaded = load([](auto & battle) { detachmentOf(battle, 1).detachment.card = 999; });
    checkFailure(loaded, "army 2, detachment 1: unknown detachment 999", LoadFailure::ContentMissing);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDetachmentLargerThanCard", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.units = 2; }, "detachment 1: units 2");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectParkedGroundDetachment", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.flags |= detachment_flag::parked; },
                "for detachment 123");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDetachmentCostDifferentFromCard", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.detachmentCost = 99; }, "cost 99 instead of 100");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnitTypeDifferentFromCard", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.unitTypes.front() = 2; }, "unit type 2 instead of 1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectSurvivorInUnusedUnitGroup", "[io][save][detachment]")
{
    checkDamage([](auto & battle) { detachmentOf(battle, 0).detachment.live = {0, 1}; }, "units of a type");
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_ListDistinctUnitTypesInCardOrder", "[io][save][detachment]")
{
    CHECK(savedDetachment().substr(26, 8) == "\xca\0\x65\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_ExcludeDetachedUnitsFromLiveCounts", "[io][save][detachment]")
{
    game->session.units.front().detached = true;
    CHECK(savedDetachment().substr(34, 8) == "\x01\0\x01\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_IncludeMissingUnitsInDetachmentSize", "[io][save][detachment]")
{
    game->session.count = 2;
    game->session.armies.at(1).missingUnits.front() = 1;
    CHECK(savedDetachment().substr(2, 2) == "\x03\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_KeepOneBasedDetachmentSlot", "[io][save][detachment]")
{
    CHECK(savedDetachment().substr(14, 2) == "\x03\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_StripPoseFlagsFromDetachmentFacing", "[io][save][detachment]")
{
    game->session.armies.at(1).anchors.front().facing = 0x15;
    CHECK(savedDetachment().starts_with("\x05\0"sv));
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_RejectSplitUnitTypeRuns", "[io][save][detachment]")
{
    game->session.units.at(1).unitType = &second;
    game->session.units.at(2).unitType = &first;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_PreserveAutosave_If_UnitTypeExceedsCardCapacity", "[io][save][detachment]")
{
    write("0.dat", "previous");
    game->session.units.at(2).unitType = &first;

    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
