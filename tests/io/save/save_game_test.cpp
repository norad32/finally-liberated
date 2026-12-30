#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <span>

namespace
{

using save_io::checkSave;
using save_io::decodeSave;
using save_io::encodeSave;
using save_io::SaveGame;

save_io::SavedUnit unit(uint32_t id, uint32_t flags)
{
    save_io::SavedUnit saved;
    saved.unit.id = id;
    saved.unit.flags = flags;
    return saved;
}

// One army with every kind of unit. No game data is needed for any of this.
save_io::SavedBattle battle()
{
    save_io::SavedDetachment detachment;
    detachment.detachment.live = {3, 2, 0, 0};
    detachment.units = {
        unit(1, 0),
        unit(2, unit_flag::squad),
        unit(3, unit_flag::flyer),
        unit(4, unit_flag::multipleHits),
        unit(5, unit_flag::multipleHits | unit_flag::titan),
    };
    detachment.units.at(1).squad.emplace().transport = 7;
    detachment.units.at(2).flyer.emplace().altitude = 32;
    detachment.units.at(3).equipment.emplace().shields = 4;
    detachment.units.at(4).equipment.emplace();
    detachment.units.at(4).titan.emplace().pages.back() = 9;

    save_io::SavedCompany company;
    company.company.detachments = 1;
    company.detachments.push_back(detachment);

    save_io::SavedPlayer player;
    player.player.companies = 1;
    player.companies.push_back(company);

    save_io::SavedBattle saved;
    saved.players.push_back(player);
    saved.buildings.emplace_back().damage = 3;
    saved.objectives.emplace_back().owner = -1;
    saved.movingBarrages.emplace_back().motion.emplace().radius = 2;
    saved.losses.emplace_back().frame = 5;
    saved.selection.selected = 6;
    return saved;
}

SaveGame quickBattle()
{
    SaveGame saved;
    saved.saveSlotRecord.version = 1090;
    saved.saveSlotRecord.flags = session_flag::quickBattle;
    saved.players.front().emplace().regiment.name.front() = 'A';
    saved.battle = battle();
    return saved;
}

SaveGame campaign()
{
    SaveGame saved;
    saved.saveSlotRecord.version = 1090;
    auto & content = saved.campaign.emplace();
    content.regions.resize(map_limits::regionCount);
    content.regions.front().rewardRegiment.emplace();
    content.regions.front().rewards = {11017};
    content.regions.back().enemyCount = 0x82;
    content.regions.back().enemies.resize(2);
    content.regiments.resize(3);
    content.transferList.emplace_back().labels = {"Red", "IV"};
    content.looseDetachments.emplace_back().strength = 2;
    return saved;
}

// The bytes only stay the same if nothing was lost on the way.
bool survivesRoundTrip(const SaveGame & saved)
{
    const auto bytes = encodeSave(saved);
    const auto decoded = decodeSave(bytes);
    return decoded && checkSave(*decoded) && (encodeSave(*decoded) == bytes);
}

} // namespace

TEST_CASE("DecodeSave_Should_KeepQuickBattle", "[io][save][snapshot]")
{
    CHECK(survivesRoundTrip(quickBattle()));
}

TEST_CASE("DecodeSave_Should_KeepCampaign", "[io][save][snapshot]")
{
    CHECK(survivesRoundTrip(campaign()));
}

TEST_CASE("DecodeSave_Should_KeepCampaignBattle", "[io][save][snapshot]")
{
    auto saved = campaign();
    saved.saveSlotRecord.flags = session_flag::tacticalSave;
    saved.saveSlotRecord.battle = 1;
    saved.battle = battle();
    CHECK(survivesRoundTrip(saved));
}

TEST_CASE("DecodeSave_Should_RejectEveryShorterFile", "[io][save][snapshot]")
{
    auto bytes = encodeSave(quickBattle());

    while (!bytes.empty())
    {
        bytes.pop_back();
        const auto decoded = decodeSave(bytes);
        REQUIRE_FALSE(decoded);
        REQUIRE(decoded.error().kind == LoadFailure::TooShort);
    }
}

TEST_CASE("CheckSave_Should_NameUnitWhoseNumberIsUsedTwice", "[io][save][snapshot]")
{
    auto saved = quickBattle();
    saved.battle = battle();
    saved.battle->players.front().companies.front().detachments.front().units.back().unit.id = 1;
    const auto checked = checkSave(saved);
    REQUIRE_FALSE(checked);
    CHECK(checked.error().detail == "army 1, detachment 1, unit 5: unit number 1 is used twice");
}

TEST_CASE("DecodeSave_Should_NameNumberOfRecords_If_ItIsTooLarge", "[io][save][snapshot]")
{
    auto saved = quickBattle();
    auto content = battle();
    content.losses.clear();
    saved.battle = content;
    auto bytes = encodeSave(saved);
    // The save ends with the number of losses, which is 0.
    std::ranges::fill(std::span{bytes}.last(4), uint8_t{1});
    const auto decoded = decodeSave(bytes);
    REQUIRE_FALSE(decoded);
    CHECK(decoded.error().kind == LoadFailure::Damaged);
    CHECK(decoded.error().detail.starts_with("16843009 records should follow at byte "));
}

TEST_CASE("CheckSave_Should_RejectSelectionThatDoesNotExist", "[io][save][snapshot]")
{
    auto saved = quickBattle();
    saved.battle = battle();
    saved.battle->selection.selected = 99;
    CHECK_FALSE(checkSave(saved));
}

TEST_CASE("CheckSave_Should_RejectUnknownPlayMode", "[io][save][snapshot]")
{
    auto saved = quickBattle();
    saved.playMode = 2;
    const auto checked = checkSave(saved);
    REQUIRE_FALSE(checked);
    CHECK(checked.error().kind == LoadFailure::Damaged);
}

TEST_CASE("CheckSave_Should_RejectStrategicSaveMarkedAsABattle", "[io][save][snapshot]")
{
    auto saved = campaign();
    saved.saveSlotRecord.flags = GENERATE(0U, 0x10U);
    saved.saveSlotRecord.battle = 1;
    const auto checked = checkSave(saved);
    REQUIRE_FALSE(checked);
    CHECK(checked.error().kind == LoadFailure::Damaged);
}

TEST_CASE("CheckSave_Should_RequireBattleMarkerForTacticalCampaign", "[io][save][snapshot]")
{
    auto saved = campaign();
    saved.saveSlotRecord.flags = GENERATE(0x04U, 0x14U, 0x44U, 0x54U);
    saved.saveSlotRecord.battle = 0;
    const auto checked = checkSave(saved);
    REQUIRE_FALSE(checked);
    CHECK(checked.error().kind == LoadFailure::Damaged);
}

TEST_CASE("CheckSave_Should_RejectMissingUnitBeforeAirStrike", "[io][save][snapshot]")
{
    auto saved = quickBattle();
    saved.battle->selection.priorSelection = 7;
    const auto checked = checkSave(saved);
    REQUIRE_FALSE(checked);
    CHECK(checked.error().kind == LoadFailure::Damaged);
}

TEST_CASE("DecodeSave_Should_SurviveDamageAnywhere", "[io][save][snapshot]")
{
    const auto original = encodeSave(quickBattle());

    for (size_t i = 0; i < original.size(); i++)
    {
        auto bytes = original;
        bytes.at(i) = UINT8_MAX;
        const auto decoded = decodeSave(bytes);

        // Either refused or read without inventing anything.
        REQUIRE((!decoded || (encodeSave(*decoded).size() <= bytes.size())));
    }
}
