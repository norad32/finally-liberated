#include "fl/battle/map.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/platform/files.hpp"
#include "support/battle_files.hpp"
#include "support/quick_battle.hpp"
#include "support/sprite_files.hpp"
#include "ui/quick_battle.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <filesystem>
#include <memory>
#include <new>
#include <string_view>

namespace
{

constexpr int madboyz = 3208;
constexpr int wildboyzMob = 13136;
constexpr int knightPaladin = 1206;

void openCompany(Game & game)
{
    game.quickBattleSetup.reset(new (std::nothrow) QuickBattleSetup{});
    REQUIRE(game.quickBattleSetup);
    auto & setup = *game.quickBattleSetup;
    auto & commander = setup.imported.front();
    commander.nationality.front() = commander.category.front() = 1;
    setup.companies.front().companyCommander = &commander;
    auto & screen = setup.companyScreen;
    screen.cards.allocate(game.catalogue.detachmentCardCount);
    screen.previews.allocate(5);
    screen.controls_count = 1;
    screen.controls.front().id = 210; // Buy
    screen.controls.front().rect = {.w = 1, .h = 1};
    game.screen = Screen::Army;
    quickBattleInput(&game, {.type = EventType::Key, .key = '1'});
    REQUIRE(game.screen == Screen::CompanyScreen);
}

void togglePaladin(Game & game)
{
    for (const char letter : std::string_view{"paladin"})
    {
        quickBattleInput(&game, {.type = EventType::Key, .key = letter, .controlHeld = true});
    }
}

struct OrkCompany : test_support::BattleFiles
{
    std::unique_ptr<Game> game = std::make_unique<Game>();
    // Use the fixture's single-model sprites for each member of the detachment.
    UnitType wild{.key = unit_key::wildboyz, .cost = 15, .flags = 0x20U, .halfMovementRate = 10};
    UnitType mad{.key = madboyz, .cost = 15, .flags = 0x20U, .halfMovementRate = 10};
    std::array<DetachmentCard, 2> cards{
        DetachmentCard{.key = wildboyzMob,
                       .nationality = 1,
                       .class_mask = 1,
                       .cost = 60,
                       .count = 4,
                       .unitTypes = {&wild, &wild, &wild, &wild}},
        DetachmentCard{.key = 13138,
                       .nationality = 1,
                       .class_mask = 1,
                       .cost = 60,
                       .count = 4,
                       .unitTypes = {&mad, &mad, &mad, &mad}},
    };

    OrkCompany()
    {
        using test_support::littleWord;
        game->root = root.c_str();
        game->catalogue.detachmentCards = cards.data();
        game->catalogue.detachmentCardCount = cards.size();
        write("tga/o_setup.tga", read("tga/setup.tga"));
        const auto caption = littleWord(1) + littleWord(1) + littleWord(2) + "%s";
        write("spmarine.res", resources({{"OrkBrief", deploymentDialog()}, {"AnnBriefStr", caption}}));
    }

    void chooseCompany() const
    {
        auto & session = game->session;
        session.flags = session_flag::quickBattle;
        session.scenario = 0x1100;
        session.armyType = session.armies.front().armyType = army_type::ork;
        session.armies.at(1).armyType = army_type::imperial;
        REQUIRE(loadMap(game->root, "PLAIN.MPP", session.map));
        game->setup.resourcePoints.front() = 60;
        openCompany(*game);
        REQUIRE(readAsset(game->root, "spmarine.res", &game->quickBattleSetup->resources));
    }

    void buyFirstMob() const
    {
        quickBattleInput(game.get(), {.type = EventType::Key, .key = key_code::enter});
        quickBattleInput(game.get(), {.type = EventType::Key, .key = 'd'});
        REQUIRE(game->screen == Screen::Briefing);
        REQUIRE(game->session.count == 4);
    }
};

} // namespace

TEST_CASE_METHOD(OrkCompany, "QuickBattleInput_Should_HideWildboyzAgain_If_PaladinIsRepeated", "[ui][quick-battle]")
{
    chooseCompany();
    togglePaladin(*game);
    togglePaladin(*game);
    buyFirstMob();
    CHECK(game->session.units.front().unitType->key == madboyz);
}

TEST_CASE_METHOD(OrkCompany, "StartQuickBattle_Should_RequirePaladinAgainForTheNextCompany", "[ui][quick-battle]")
{
    const bool unlockAgain = GENERATE(false, true);
    chooseCompany();
    togglePaladin(*game);
    buyFirstMob();
    for (auto & unit : game->session.allUnits())
    {
        unit.flags |= unit_flag::done;
    }
    REQUIRE(startQuickBattle(game.get()));
    REQUIRE(game->session.units.front().unitType->key == unit_key::wildboyz);
    endSession(game.get());

    chooseCompany();
    if (unlockAgain)
    {
        togglePaladin(*game);
    }
    buyFirstMob();
    for (const auto & unit : game->session.allUnits())
    {
        CHECK(unit.unitType->key == (unlockAgain ? unit_key::wildboyz : madboyz));
    }
}

TEST_CASE_METHOD(test_support::QuickBattle, "LoadSlot_Should_HideTheKnightPaladinInTheCodexButKeepItInTheArmy", "[ui][save]")
{
    type.key = knightPaladin;
    type.flags = 0x40U;
    type.hits = 3;
    for (auto & unit : game->session.allUnits())
    {
        unit.flags |= unit_flag::multipleHits;
    }
    cards.front().key = 11140;
    saveAndExit();

    REQUIRE(std::filesystem::create_directory(root / "pedia"));
    write("pedia/unit1206.tga", read("tga/setup.tga"));
    write("pedia/unit1206.txt", "Knight Paladin");
    write("pedia/unit1.tga", read("tga/setup.tga"));
    write("pedia/unit1.txt", "Walker");
    std::array walkers{type, UnitType{.key = 1, .flags = 0x40U}};
    game->catalogue.unitTypes = walkers.data();
    game->catalogue.unitTypeCount = walkers.size();
    openCompany(*game);
    togglePaladin(*game);
    closeQuickBattle(game.get());
    game->setup.codexUnit = &walkers.front();
    REQUIRE(openCodex(game.get()));
    REQUIRE(game->setup.preview.unitType->key == knightPaladin);
    freeSetup(&game->setup);

    REQUIRE(loadSlot(game.get(), 2));
    REQUIRE(game->session.units.front().unitType->key == knightPaladin);
    game->setup.codexUnit = &walkers.front();
    REQUIRE(openCodex(game.get()));
    CHECK(game->setup.preview.unitType->key == 1);
}
