#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

const Weapon * findWeapon(const Catalogue * catalogue, int key)
{
    if ((key < 0) || (key > INT16_MAX))
    {
        return nullptr;
    }

    const std::span<const Weapon> entries{catalogue->weapons, catalogue->weapon_count};
    const auto found = std::ranges::lower_bound(entries, key, {}, &Weapon::key);
    return found != entries.end() && (found->key == key) ? &*found : nullptr;
}

const DetachmentCard * findDetachmentCard(const Catalogue * catalogue, int key)
{
    for (const auto & item : std::span{catalogue->detachmentCards, catalogue->detachmentCardCount})
    {
        if (item.key == key)
        {
            return &item;
        }
    }

    return nullptr;
}

namespace
{

bool copyField(Reader * reader, void * field, size_t length)
{
    const uint8_t * data = take(reader, length);

    if (data == nullptr)
    {
        return false;
    }

    memcpy(field, data, length);
    return true;
}

bool weapons(Reader reader, CatalogueStorage * catalogue)
{
    constexpr size_t headerBytes = 12;
    constexpr size_t weaponBytes = 42;
    const uint8_t * signature = take(&reader, headerBytes);
    catalogue->weapon_count = dword(&reader);

    if ((signature == nullptr) || (memcmp(signature, "WEAPON", sizeof "WEAPON") != 0) || (catalogue->weapon_count == 0U) ||
        ((reader.left % weaponBytes) != 0U) || (catalogue->weapon_count != reader.left / weaponBytes))
    {
        return false;
    }

    catalogue->weapon_data.allocate(catalogue->weapon_count);
    catalogue->weapons = catalogue->weapon_data.data();

    if (catalogue->weapons == nullptr)
    {
        return false;
    }

    for (auto & entry : catalogue->weapon_data.view())
    {
        Weapon * weapon = &entry;
        weapon->flags = dword(&reader);
        weapon->key = binary::signedWord(&reader);
        weapon->sound = binary::signedWord(&reader);
        weapon->primary = binary::signedWord(&reader);
        weapon->secondary = binary::signedWord(&reader);
        weapon->range = byte(&reader);
        weapon->penetration = binary::signedByte(&reader);
        weapon->rateOfFire = binary::signedByte(&reader);
        byte(&reader);

        if (!copyField(&reader, weapon->name.data(), weapon->name.size() - 1))
        {
            return false;
        }
    }

    std::ranges::sort(catalogue->weapon_data.view(), {}, &Weapon::key);
    return true;
}

bool connectWeapons(UnitType & unitType, const Catalogue & catalogue)
{
    // A negative key designates an unassigned weapon slot with a placeholder range.
    constexpr uint8_t unassignedRange = 200;

    for (size_t weaponSlotIndex = 0; weaponSlotIndex < unitType.count; weaponSlotIndex++)
    {
        const auto key = unitType.weapons.at(weaponSlotIndex);
        uint8_t range = unassignedRange;

        if (key >= 0)
        {
            const Weapon * weapon = findWeapon(&catalogue, key);

            if (weapon == nullptr)
            {
                return false;
            }

            unitType.weapon.at(weaponSlotIndex) = weapon;
            range = weapon->range;
        }

        const auto bank = ((unitType.split != 0) && std::cmp_greater_equal(weaponSlotIndex, unitType.split)) ? 1U : 0U;
        auto & maximum = unitType.range.at(bank);
        maximum = std::max(maximum, range);
    }

    return true;
}

/* UNIT.DAT interleaves variable-length names and parallel weapon slot arrays. */
bool readUnitTypes(Reader reader, CatalogueStorage * catalogue)
{
    constexpr size_t headerBytes = 13;
    constexpr size_t minimumUnitTypeBytes = 130;
    const uint8_t * signature = take(&reader, headerBytes);
    catalogue->unitTypeCount = dword(&reader);

    if ((signature == nullptr) || (memcmp(signature, "UNITDATA", sizeof "UNITDATA") != 0) || (catalogue->unitTypeCount == 0U) ||
        (catalogue->unitTypeCount > reader.left / minimumUnitTypeBytes))
    {
        return false;
    }

    catalogue->unitTypeData.allocate(catalogue->unitTypeCount);
    catalogue->unitTypes = catalogue->unitTypeData.data();

    if (catalogue->unitTypes == nullptr)
    {
        return false;
    }

    for (auto & entry : catalogue->unitTypeData.view())
    {
        UnitType * unitType = &entry;
        unitType->key = binary::signedWord(&reader);
        unitType->auxiliarySpriteKey = binary::signedWord(&reader);
        unitType->flags = dword(&reader);
        unitType->transportCapacity = byte(&reader);
        unitType->icon = dword(&reader);
        const size_t length = byte(&reader);

        if ((length >= sizeof unitType->name) || !copyField(&reader, unitType->name.data(), length))
        {
            return false;
        }

        unitType->halfMovementRate = binary::signedByte(&reader);
        unitType->movement = binary::signedByte(&reader);
        unitType->closeAssaultFactor = binary::signedByte(&reader);

        if (!copyField(&reader, unitType->armour.data(), sizeof unitType->armour))
        {
            return false;
        }

        unitType->voice = byte(&reader);
        unitType->count = byte(&reader);

        if (unitType->count > unitType->weapons.size())
        {
            return false;
        }

        unitType->shieldType = byte(&reader);
        unitType->shields = byte(&reader);
        unitType->hits = byte(&reader);
        unitType->cost = binary::signedWord(&reader);

        for (auto & footprint : unitType->footprintByFacing)
        {
            footprint = byte(&reader);
            unitType->combinedFootprint |= footprint;
        }

        for (auto & damage : unitType->damage)
        {
            damage = dword(&reader);
        }

        for (auto & key : std::span{unitType->weapons}.first(unitType->count))
        {
            key = binary::signedWord(&reader);
        }

        if (!copyField(&reader, unitType->weaponsInSlot.data(), unitType->count) ||
            !copyField(&reader, unitType->baseHitChance.data(), unitType->count) ||
            !copyField(&reader, unitType->offsets.data(), unitType->count * sizeof unitType->offsets.front()))
        {
            return false;
        }

        unitType->split = binary::signedWord(&reader);
        unitType->lastBankStarts.front() = binary::signedWord(&reader);
        unitType->lastBankStarts.at(1) = binary::signedWord(&reader);

        if (!connectWeapons(*unitType, *catalogue))
        {
            return false;
        }
    }

    return !reader.failed && (reader.left == 0U);
}

bool readDetachmentCards(Reader reader, CatalogueStorage * catalogue)
{
    constexpr size_t headerBytes = 13;
    constexpr size_t minimumCardBytes = 36;
    constexpr size_t reservedBytes = 5;
    const uint8_t * signature = take(&reader, headerBytes);
    catalogue->detachmentCardCount = dword(&reader);

    if ((signature == nullptr) || (memcmp(signature, "SUPPORT", sizeof "SUPPORT") != 0) ||
        (catalogue->detachmentCardCount == 0U) || (catalogue->detachmentCardCount > reader.left / minimumCardBytes))
    {
        return false;
    }

    catalogue->detachmentCardData.allocate(catalogue->detachmentCardCount);
    catalogue->detachmentCards = catalogue->detachmentCardData.data();

    if (catalogue->detachmentCards == nullptr)
    {
        return false;
    }

    const auto entries = catalogue->unitTypeData.view();

    for (auto & entry : catalogue->detachmentCardData.view())
    {
        DetachmentCard * card = &entry;
        card->key = binary::signedWord(&reader);
        card->flags = dword(&reader);

        for (auto & icon : card->icons)
        {
            icon = dword(&reader);
        }

        size_t length = byte(&reader);

        if ((length >= sizeof card->name) || !copyField(&reader, card->name.data(), length))
        {
            return false;
        }

        length = byte(&reader);

        if ((length >= sizeof card->category) || !copyField(&reader, card->category.data(), length))
        {
            return false;
        }

        take(&reader, reservedBytes);
        card->count = byte(&reader);
        card->nationality = dword(&reader);
        card->class_mask = dword(&reader);
        card->experience = byte(&reader);
        byte(&reader);

        if (std::cmp_greater(card->count, card->unitTypes.size()))
        {
            return false;
        }

        for (int j = 0; j < card->count; j++)
        {
            const int16_t key = binary::signedWord(&reader);

            const auto found = std::ranges::find(entries, key, &UnitType::key);

            if (found == entries.end())
            {
                return false;
            }

            card->unitTypes.at(j) = &*found;
            card->cost += found->cost;
        }
    }

    return !reader.failed && (reader.left == 0U);
}

} // namespace

bool loadCatalogue(const char * root, CatalogueStorage * catalogue)
{
    CatalogueStorage next{};
    Asset file;
    const auto load = [&](const char * path, auto decode)
    { return readAsset(root, path, &file) && decode(Reader{.p = file.bytes, .left = file.size, .failed = false}, &next); };

    if (!load("dat/weapon.dat", weapons) || !load("dat/unit.dat", readUnitTypes) ||
        !load("dat/support.dat", readDetachmentCards))
    {
        return false;
    }

    *catalogue = std::move(next);
    return true;
}
