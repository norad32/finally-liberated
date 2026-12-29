#include "ui/quick_battle.hpp"
#include <catch2/catch_test_macros.hpp>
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
