#include "fl/battle/ai_army.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapon_slots.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{

constexpr int largestRegionalArmy = 3000;
constexpr int unavailable = -1;

using ArmyList = std::array<int16_t, map_limits::detachmentSlots>;
constexpr size_t armySizes = 5;
using ArmyLists = std::array<ArmyList, armySizes>;

// One list for each 1,000 points above the largest regional army. The last one covers everything larger.
constexpr ArmyLists imperialLists = {
    {
        {11102, 11138, 11122, 11122, 11130, 11110, 11134, 11120, 11157, 11118, 11146, 11120, 11122, 11130, 11120, 11126},
        {11118, 11138, 11130, 11122, 11130, 11152, 11118, 11120, 11157, 11118, 11146, 11120, 11138, 11130, 11120, 11123},
        {11123, 11138, 11152, 11154, 11130, 11152, 11154, 11154, 11157, 11118, 11146, 11120, 11122, 11130, 11120, 11157},
        {11123, 11154, 11152, 11154, 11130, 11154, 11154, 11154, 11154, 11118, 11146, 11146, 11118, 11130, 11120, 11130},
        {11123, 11154, 11153, 11154, 11154, 11154, 11154, 11154, 11154, 11154, 11154, 11154, 11118, 11154, 11126, 11130},
    },
};

constexpr ArmyLists orkLists = {
    {
        {13166, 13162, 13132, 13142, 13128, 13112, 13130, 13128, 13110, 13114, 13110, 13128, 13130, 13112, 13110, 13162},
        {13166, 13170, 13166, 13170, 13128, 13112, 13130, 13128, 13110, 13114, 13110, 13128, 13130, 13112, 13110, 13114},
        {13164, 13164, 13170, 13170, 13166, 13166, 13130, 13128, 13110, 13114, 13110, 13128, 13130, 13112, 13110, 13114},
        {13164, 13164, 13164, 13164, 13170, 13170, 13166, 13166, 13130, 13114, 13110, 13128, 13130, 13112, 13110, 13114},
        {13164, 13164, 13164, 13164, 13164, 13164, 13164, 13164, 13130, 13112, 13110, 13128, 13130, 13142, 13110, 13110},
    },
};

// Campaign regions only hold Orks. An Imperial army replaces each detachment with a similar one.
int imperialKey(int ork)
{
    static constexpr std::array<std::pair<int, int>, 36> pairs = {
        {
            {13159, 11100}, {13140, 11110}, {13106, 11116}, {13154, 11162}, {13148, 11163}, {13158, 11166},
            {13152, 11169}, {13156, 11170}, {13150, 11175}, {13108, 11150}, {13136, 11158}, {13138, 11160},
            {13134, 11120}, {13162, 11118}, {13122, 11122}, {13124, 11124}, {13126, 11134}, {13128, 11138},
            {13130, 11130}, {13132, 11157}, {13120, 11126}, {13118, 11124}, {13110, 11136}, {13112, 11128},
            {13144, 11104}, {13160, 11106}, {13142, 11102}, {13116, 11148}, {13146, 11108}, {13104, 11132},
            {13161, 11153}, {13163, 11155}, {13114, 11146}, {13166, 11146}, {13170, 11152}, {13164, 11154},
        },
    };

    const auto * const pair = std::ranges::find(pairs, ork, &std::pair<int, int>::first);
    return pair == pairs.end() ? unavailable : pair->second;
}

void assignCard(const Catalogue & catalogue, Regiment & army, int index, int key)
{
    const DetachmentCard * card = findDetachmentCard(&catalogue, key);
    army.keys.at(index) = static_cast<int16_t>(card != nullptr ? key : unavailable);
    army.strength.at(index) = card != nullptr ? card->count : 0;
}

void useList(const Catalogue & catalogue, Regiment & army, const ArmyList & list)
{
    army.detachmentCount = army.companies * 4;

    for (int i = 0; i < army.detachmentCount; i++)
    {
        army.company.at(i) = static_cast<uint8_t>(i / 4);
        army.detachmentSlots.at(i) = static_cast<uint8_t>((i % 4) + 1);
        assignCard(catalogue, army, i, list.at(i));
    }
}

int rollWeapon(const Catalogue & catalogue, const WeaponSlot & weaponSlot, Random & random, const char * site)
{
    std::vector<int> keys;

    for (const OptionalWeapon & option : weaponSlot.options)
    {
        const Weapon * weapon = findWeapon(&catalogue, option.key);

        if ((weapon != nullptr) && ((weapon->flags & weaponSlot.classes) != 0U))
        {
            keys.push_back(option.key);
        }
    }

    return keys.empty() ? 0 : keys.at(drawAt(&random, site) % keys.size());
}

} // namespace

Regiment aiArmy(const Catalogue & catalogue, const Regiment & region, int armyType, int resourcePoints, Random & random)
{
    Regiment army = region;

    if (resourcePoints > largestRegionalArmy)
    {
        constexpr int step = 1000;
        drawAt(&random, "build_force:1"); // The result is unused, but later rolls depend on it.
        const auto & lists = armyType == army_type::ork ? orkLists : imperialLists;
        const int size = std::min((resourcePoints - largestRegionalArmy - 1) / step, static_cast<int>(lists.size()) - 1);
        useList(catalogue, army, lists.at(size));
    }
    else if (armyType == army_type::imperial)
    {
        for (int i = 0; i < army.detachmentCount; i++)
        {
            assignCard(catalogue, army, i, imperialKey(army.keys.at(i)));
        }
    }

    return army;
}

void armAiUnit(const Catalogue & catalogue, Unit & unit, Random & random)
{
    const UnitType & type = *unit.unitType;

    if ((type.flags & unit_type_flag::hasOptionalWeapons) == 0U)
    {
        return;
    }

    std::array<int, 4> weaponSlotIndices{};
    int count = 0;

    for (int i = 0; std::cmp_less(i, type.count) && std::cmp_less(count, weaponSlotIndices.size()); i++)
    {
        if (type.weapons.at(i) == -1)
        {
            weaponSlotIndices.at(count++) = i;
        }
    }

    const char * site = type.key == unit_key::deathstrike ? "build_slots:1" : "build_slots:2";
    int key = 0;

    for (int i = 0; i < count; i++)
    {
        // Later rolls depend on this order: larger Titans arm their second weapon slot first.
        const int weaponSlot = (count > 2) && (i < 2) ? 1 - i : i;

        if ((i == 0) || (type.key != unit_key::warhound))
        {
            key = rollWeapon(catalogue, *weaponSlotOptions(type.key, weaponSlot), random, site);
        }

        setSlotWeapon(&catalogue, unit, weaponSlotIndices.at(weaponSlot), key);
    }
}
