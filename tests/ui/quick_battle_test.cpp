#include "fl/campaign/strategic_map.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "ui/quick_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>
#include <new>

namespace
{

struct Companies
{
    CompanyCommander companyCommander{};
    std::unique_ptr<QuickBattleSetup> quickBattleSetup{new (std::nothrow) QuickBattleSetup{}};
};

} // namespace

TEST_CASE_METHOD(Companies, "ChosenCompany_Should_StayOnScreen", "[ui][quick-battle]")
{
    quickBattleSetup->companies.front().companyCommander = quickBattleSetup->companies.at(2).companyCommander =
        &companyCommander;
    quickBattleSetup->companySlot = 2;
    CHECK(chosenCompany(*quickBattleSetup) == 2);
}

TEST_CASE_METHOD(Companies, "ChosenCompany_Should_BeTheFirst_If_CompanyCommanderListWasCancelled", "[ui][quick-battle]")
{
    quickBattleSetup->companies.at(1).companyCommander = &companyCommander;
    quickBattleSetup->companySlot = 3;
    CHECK(chosenCompany(*quickBattleSetup) == 1);
}

TEST_CASE("QuickBattleInput_Should_OfferCompanyCommanders_If_AddingACampaignCompany", "[ui][campaign]")
{
    auto game = std::make_unique<Game>();
    game->screen = Screen::Army;
    game->session.strategicMap.reset(new (std::nothrow) StrategicMap{});
    REQUIRE(game->session.strategicMap);
    game->quickBattleSetup.reset(new (std::nothrow) QuickBattleSetup{});
    REQUIRE(game->quickBattleSetup);
    const CompanyCommander companyCommander{};
    game->quickBattleSetup->companies.front().companyCommander = &companyCommander;
    const int key = GENERATE('2', 'a');
    quickBattleInput(game.get(), {.type = EventType::Key, .key = key});
    CHECK(game->screen == Screen::CompanyCommander);
}
