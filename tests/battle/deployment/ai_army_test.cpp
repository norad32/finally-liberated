#include "fl/battle/ai_army.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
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

        catalogue.detachmentCards = cards.data();
        catalogue.detachmentCardCount = cards.size();
        region->companies = 1;
    }

    void addDetachment(int16_t key) const
    {
        const int index = region->detachmentCount++;
        region->keys.at(index) = key;
        region->detachmentSlots.at(index) = static_cast<uint8_t>(index + 1);
        region->strength.at(index) = 5;
    }

    std::vector<int16_t> keys(int armyType, int resourcePoints)
    {
        const auto army = std::make_unique<Regiment>(aiArmy(catalogue, *region, armyType, resourcePoints, random));
        const auto used = std::span{army->keys}.first(army->detachmentCount);
        return {used.begin(), used.end()};
    }

    std::vector<DetachmentCard> cards;
    Catalogue catalogue{};
    std::unique_ptr<Regiment> region = std::make_unique<Regiment>();
    Random random{};
};

struct Workshop
{
    // Together they fit every weapon slot of a Reaver. The last two also fit a Warhound.
    std::array<Weapon, 4> weapons{
        {
            {.key = 1037, .flags = 0x20000U},
            {.key = 1045, .flags = 0x110000U},
            {.key = 1067, .flags = 0x50000U},
            {.key = 1070, .flags = 0x50000U},
        },
    };
    Catalogue catalogue{};
    UnitType type{.flags = unit_type_flag::hasOptionalWeapons};
    Unit unit{};
    Random random{};

    Workshop()
    {
        catalogue.weapons = weapons.data();
        catalogue.weapon_count = weapons.size();
        unit.unitType = &type;
    }

    void arm(int key, int weaponSlotCount)
    {
        type.key = static_cast<int16_t>(key);
        type.count = static_cast<uint8_t>(weaponSlotCount);
        std::ranges::fill(std::span{type.weapons}.first(weaponSlotCount), int16_t{-1});
        armAiUnit(catalogue, unit, random);
    }
};

} // namespace

TEST_CASE_METHOD(Workshop, "ArmAiUnit_Should_FillEveryWeaponSlot_If_Titan", "[battle][ai]")
{
    arm(1502, 3);
    CHECK(std::ranges::none_of(std::span{unit.weaponSlots}.first(3), [](const Weapon * weapon) { return weapon == nullptr; }));
}

TEST_CASE_METHOD(Workshop, "ArmAiUnit_Should_EquipPair_If_Warhound", "[battle][ai]")
{
    random.state = GENERATE(1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U);
    arm(1500, 2);
    REQUIRE(unit.weaponSlots.front() != nullptr);
    CHECK(unit.weaponSlots.front() == unit.weaponSlots.at(1));
}

TEST_CASE_METHOD(Workshop, "ArmAiUnit_Should_KeepStandardWeapons_If_NotConfigurable", "[battle][ai]")
{
    type.flags = 0;
    arm(1502, 3);
    CHECK(unit.weaponSlots.front() == nullptr);
}

TEST_CASE_METHOD(Workshop, "ArmAiUnit_Should_LeaveTheWarhoundUnarmedWithoutACompatiblePair", "[battle][ai]")
{
    const bool listed = GENERATE(false, true);
    CAPTURE(listed);
    catalogue.weapon_count = listed ? 2 : 1;
    weapons.at(1).flags = 0x80000U;
    arm(unit_key::warhound, 2);
    CHECK(unit.weaponSlots.front() == nullptr);
    CHECK(unit.weaponSlots.at(1) == nullptr);
}

TEST_CASE_METHOD(Workshop, "ArmAiUnit_Should_PutTheDeathstrikeMissileInTheSecondSlot", "[battle][ai]")
{
    weapons.front() = {.key = 1003, .flags = 0x80000U};
    type.key = unit_key::deathstrike;
    type.count = 2;
    type.weapons = {-2, -1};
    armAiUnit(catalogue, unit, random);
    CHECK(unitWeapon(unit, 0) == nullptr);
    CHECK(unitWeapon(unit, 1) == &weapons.front());
}

TEST_CASE_METHOD(Workshop, "ArmAiUnit_Should_KeepTheFixedGunAfterFourWarlordWeaponSlots", "[battle][ai]")
{
    weapons.back() = {.key = 1069, .flags = 0x80000U};
    unit.flags = unit_flag::titan;
    type.key = unit_key::warlord;
    type.count = 5;
    type.weapons = {-1, -1, -1, -1, 1067};
    unit.weaponSlots.at(4) = &weapons.at(2);
    armAiUnit(catalogue, unit, random);
    REQUIRE(unitWeapon(unit, 3) == &weapons.back());
    CHECK(unitWeapon(unit, 4) == &weapons.at(2));
}

TEST_CASE_METHOD(ArmyRequest, "AiArmy_Should_UseRegionalOrks_If_ResourcePointsAreAtMost3000", "[battle][ai]")
{
    addDetachment(13162);
    addDetachment(13128);
    CHECK(keys(army_type::ork, largestRegionalArmy) == std::vector<int16_t>{13162, 13128});
}

TEST_CASE_METHOD(ArmyRequest, "AiArmy_Should_ReplaceOrkDetachments_If_Imperial", "[battle][ai]")
{
    addDetachment(13162);
    addDetachment(13128);
    CHECK(keys(army_type::imperial, largestRegionalArmy) == std::vector<int16_t>{11118, 11138});
}

TEST_CASE_METHOD(ArmyRequest, "AiArmy_Should_LeaveDetachmentSlotEmpty_If_NoImperialDetachmentMatches", "[battle][ai]")
{
    addDetachment(13000);
    addDetachment(13128);
    CHECK(keys(army_type::imperial, largestRegionalArmy) == std::vector<int16_t>{-1, 11138});
}

TEST_CASE_METHOD(ArmyRequest, "AiArmy_Should_GrowEvery1000ResourcePoints_If_LargeOrkArmy", "[battle][ai]")
{
    struct Example
    {
        int resourcePoints;
        std::vector<int16_t> firstCompany;
    };

    const auto example = GENERATE(Example{.resourcePoints = 3001, .firstCompany = {13166, 13162, 13132, 13142}},
                                  Example{.resourcePoints = 4000, .firstCompany = {13166, 13162, 13132, 13142}},
                                  Example{.resourcePoints = 4001, .firstCompany = {13166, 13170, 13166, 13170}},
                                  Example{.resourcePoints = 5001, .firstCompany = {13164, 13164, 13170, 13170}},
                                  Example{.resourcePoints = 8000, .firstCompany = {13164, 13164, 13164, 13164}});
    CHECK(keys(army_type::ork, example.resourcePoints) == example.firstCompany);
}

TEST_CASE_METHOD(ArmyRequest, "AiArmy_Should_UseImperialList_If_LargeImperialArmy", "[battle][ai]")
{
    CHECK(keys(army_type::imperial, largestRegionalArmy + 1) == std::vector<int16_t>{11102, 11138, 11122, 11122});
}

TEST_CASE_METHOD(ArmyRequest, "AiArmy_Should_FillEveryRegionalCompany_If_LargeArmy", "[battle][ai]")
{
    region->companies = 2;
    const auto army = std::make_unique<Regiment>(aiArmy(catalogue, *region, army_type::ork, largestRegionalArmy + 1, random));
    CHECK(army->detachmentCount == 8);
    CHECK(army->company == std::array<uint8_t, 16>{0, 0, 0, 0, 1, 1, 1, 1});
    CHECK(army->detachmentSlots == std::array<uint8_t, 16>{1, 2, 3, 4, 1, 2, 3, 4});
}

TEST_CASE_METHOD(ArmyRequest, "AiArmy_Should_KeepRegionalStartingPositions_If_LargeArmy", "[battle][ai]")
{
    region->strips.front().front() = {.x = 60, .y = 12, .facing = 6};
    const auto army = std::make_unique<Regiment>(aiArmy(catalogue, *region, army_type::ork, largestRegionalArmy + 1, random));
    CHECK(army->strips.front().front().x == 60);
}
