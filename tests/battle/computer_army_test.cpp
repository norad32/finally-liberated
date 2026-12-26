#include "fl/battle.hpp"
#include "fl/battle/computer_army.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace
{

constexpr int largestRegionalArmy = 3000;

struct ArmyRequest
{
    ArmyRequest()
    {
        constexpr std::array<int16_t, 22> known{
            13166, 13162, 13132, 13142, 13128, 13112, 13130, 13110, 13114, 13170, 13164,
            11118, 11102, 11138, 11122, 11130, 11110, 11134, 11120, 11123, 11152, 11154,
        };

        for (const int16_t key : known)
        {
            DetachmentCard card{};
            card.key = key;
            card.count = 5;
            cards.push_back(card);
        }

        catalog.detachmentCards = cards.data();
        catalog.detachmentCardCount = cards.size();
        region->companies = 1;
    }

    void addDetachment(int16_t key) const
    {
        const int index = region->detachmentCount++;
        region->keys.at(index) = key;
        region->slots.at(index) = static_cast<uint8_t>(index + 1);
        region->strength.at(index) = 5;
    }

    std::vector<int16_t> keys(int faction, int points)
    {
        const auto army = std::make_unique<Regiment>(computerArmy(catalog, *region, faction, points, rng));
        const auto used = std::span{army->keys}.first(army->detachmentCount);
        return {used.begin(), used.end()};
    }

    std::vector<DetachmentCard> cards;
    Catalog catalog{};
    std::unique_ptr<Regiment> region = std::make_unique<Regiment>();
    Random rng{};
};

struct Workshop
{
    // Together they fit every mount of a Reaver. The last two also fit a Warhound.
    std::array<Weapon, 4> weapons{
        {
            {.key = 1037, .flags = 0x20000U},
            {.key = 1045, .flags = 0x110000U},
            {.key = 1067, .flags = 0x50000U},
            {.key = 1070, .flags = 0x50000U},
        },
    };
    Catalog catalog{};
    UnitType type{.flags = unit_type_flag::configurable};
    Unit unit{};
    Random rng{};

    Workshop()
    {
        catalog.weapons = weapons.data();
        catalog.weapon_count = weapons.size();
        unit.unitType = &type;
    }

    void arm(int key, int slots)
    {
        type.key = static_cast<int16_t>(key);
        type.count = static_cast<uint8_t>(slots);
        std::ranges::fill(std::span{type.weapons}.first(slots), int16_t{-1});
        armComputerUnit(catalog, unit, rng);
    }
};

} // namespace

TEST_CASE_METHOD(Workshop, "ArmComputerUnit_Should_FillEveryMount_If_Titan", "[battle][computer]")
{
    arm(1502, 3);
    CHECK(std::ranges::none_of(std::span{unit.mounted}.first(3), [](const Weapon * weapon) { return weapon == nullptr; }));
}

TEST_CASE_METHOD(Workshop, "ArmComputerUnit_Should_MountPair_If_Warhound", "[battle][computer]")
{
    rng.state = GENERATE(1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U);
    arm(1500, 2);
    REQUIRE(unit.mounted.front() != nullptr);
    CHECK(unit.mounted.front() == unit.mounted.at(1));
}

TEST_CASE_METHOD(Workshop, "ArmComputerUnit_Should_KeepStandardWeapons_If_NotConfigurable", "[battle][computer]")
{
    type.flags = 0;
    arm(1502, 3);
    CHECK(unit.mounted.front() == nullptr);
}

TEST_CASE_METHOD(ArmyRequest, "ComputerArmy_Should_UseRegionalOrks_If_3000PointsOrFewer", "[battle][computer]")
{
    addDetachment(13162);
    addDetachment(13128);
    CHECK(keys(faction_id::ork, largestRegionalArmy) == std::vector<int16_t>{13162, 13128});
}

TEST_CASE_METHOD(ArmyRequest, "ComputerArmy_Should_ReplaceOrkDetachments_If_Imperial", "[battle][computer]")
{
    addDetachment(13162);
    addDetachment(13128);
    CHECK(keys(faction_id::imperial, largestRegionalArmy) == std::vector<int16_t>{11118, 11138});
}

TEST_CASE_METHOD(ArmyRequest, "ComputerArmy_Should_LeaveSlotEmpty_If_NoImperialDetachmentMatches", "[battle][computer]")
{
    addDetachment(13000);
    addDetachment(13128);
    CHECK(keys(faction_id::imperial, largestRegionalArmy) == std::vector<int16_t>{-1, 11138});
}

TEST_CASE_METHOD(ArmyRequest, "ComputerArmy_Should_GrowEvery1000Points_If_LargeOrkArmy", "[battle][computer]")
{
    struct Example
    {
        int points;
        std::vector<int16_t> firstCompany;
    };

    const auto example = GENERATE(Example{.points = 3001, .firstCompany = {13166, 13162, 13132, 13142}},
                                  Example{.points = 4000, .firstCompany = {13166, 13162, 13132, 13142}},
                                  Example{.points = 4001, .firstCompany = {13166, 13170, 13166, 13170}},
                                  Example{.points = 5001, .firstCompany = {13164, 13164, 13170, 13170}},
                                  Example{.points = 8000, .firstCompany = {13164, 13164, 13164, 13164}});
    CHECK(keys(faction_id::ork, example.points) == example.firstCompany);
}

TEST_CASE_METHOD(ArmyRequest, "ComputerArmy_Should_UseImperialList_If_LargeImperialArmy", "[battle][computer]")
{
    CHECK(keys(faction_id::imperial, largestRegionalArmy + 1) == std::vector<int16_t>{11102, 11138, 11122, 11122});
}

TEST_CASE_METHOD(ArmyRequest, "ComputerArmy_Should_FillEveryRegionalCompany_If_LargeArmy", "[battle][computer]")
{
    region->companies = 2;
    const auto army = std::make_unique<Regiment>(computerArmy(catalog, *region, faction_id::ork, largestRegionalArmy + 1, rng));
    CHECK(army->detachmentCount == 8);
    CHECK(army->company == std::array<uint8_t, 16>{0, 0, 0, 0, 1, 1, 1, 1});
    CHECK(army->slots == std::array<uint8_t, 16>{1, 2, 3, 4, 1, 2, 3, 4});
}

TEST_CASE_METHOD(ArmyRequest, "ComputerArmy_Should_KeepRegionalStartingPositions_If_LargeArmy", "[battle][computer]")
{
    region->strips.front().front() = {.x = 60, .y = 12, .facing = 6};
    const auto army = std::make_unique<Regiment>(computerArmy(catalog, *region, faction_id::ork, largestRegionalArmy + 1, rng));
    CHECK(army->strips.front().front().x == 60);
}
