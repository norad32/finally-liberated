#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

const Weapon * findWeapon(const Catalog * catalog, int key)
{
    if ((key < 0) || (key > INT16_MAX))
    {
        return nullptr;
    }

    const std::span<const Weapon> entries{catalog->weapons, catalog->weapon_count};
    const auto found = std::ranges::lower_bound(entries, key, {}, &Weapon::key);
    return found != entries.end() && (found->key == key) ? &*found : nullptr;
}

const DetachmentCard * findDetachmentCard(const Catalog * catalog, int key)
{
    for (const auto & item : std::span{catalog->detachmentCards, catalog->detachmentCardCount})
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

bool weapons(Reader reader, CatalogStorage * catalog)
{
    constexpr size_t headerBytes = 12;
    constexpr size_t weaponBytes = 42;
    const uint8_t * signature = take(&reader, headerBytes);
    catalog->weapon_count = dword(&reader);

    if ((signature == nullptr) || (memcmp(signature, "WEAPON", sizeof "WEAPON") != 0) || (catalog->weapon_count == 0U) ||
        ((reader.left % weaponBytes) != 0U) || (catalog->weapon_count != reader.left / weaponBytes))
    {
        return false;
    }

    catalog->weapon_data.allocate(catalog->weapon_count);
    catalog->weapons = catalog->weapon_data.data();

    if (catalog->weapons == nullptr)
    {
        return false;
    }

    for (auto & entry : catalog->weapon_data.view())
    {
        Weapon * weapon = &entry;
        weapon->flags = dword(&reader);
        weapon->key = binary::signedWord(&reader);
        weapon->sound = binary::signedWord(&reader);
        weapon->primary = binary::signedWord(&reader);
        weapon->secondary = binary::signedWord(&reader);
        weapon->range = byte(&reader);
        weapon->penetration = binary::signedByte(&reader);
        weapon->multiplier = binary::signedByte(&reader);
        byte(&reader);

        if (!copyField(&reader, weapon->name.data(), weapon->name.size() - 1))
        {
            return false;
        }
    }

    std::ranges::sort(catalog->weapon_data.view(), {}, &Weapon::key);
    return true;
}

bool connectWeapons(UnitType & unitType, const Catalog & catalog)
{
    // A negative key designates an unassigned mount with a placeholder range.
    constexpr uint8_t unassignedRange = 200;

    for (size_t slot = 0; slot < unitType.count; slot++)
    {
        const auto key = unitType.weapons.at(slot);
        uint8_t range = unassignedRange;

        if (key >= 0)
        {
            const Weapon * weapon = findWeapon(&catalog, key);

            if (weapon == nullptr)
            {
                return false;
            }

            unitType.weapon.at(slot) = weapon;
            range = weapon->range;
        }

        const auto bank = ((unitType.split != 0) && std::cmp_greater_equal(slot, unitType.split)) ? 1U : 0U;
        auto & maximum = unitType.range.at(bank);
        maximum = std::max(maximum, range);
    }

    return true;
}

/* UNIT.DAT interleaves variable-length names and parallel mount arrays. */
bool readUnitTypes(Reader reader, CatalogStorage * catalog)
{
    constexpr size_t headerBytes = 13;
    constexpr size_t minimumUnitTypeBytes = 130;
    const uint8_t * signature = take(&reader, headerBytes);
    catalog->unitTypeCount = dword(&reader);

    if ((signature == nullptr) || (memcmp(signature, "UNITDATA", sizeof "UNITDATA") != 0) || (catalog->unitTypeCount == 0U) ||
        (catalog->unitTypeCount > reader.left / minimumUnitTypeBytes))
    {
        return false;
    }

    catalog->unitTypeData.allocate(catalog->unitTypeCount);
    catalog->unitTypes = catalog->unitTypeData.data();

    if (catalog->unitTypes == nullptr)
    {
        return false;
    }

    for (auto & entry : catalog->unitTypeData.view())
    {
        UnitType * unitType = &entry;
        unitType->key = binary::signedWord(&reader);
        unitType->type = binary::signedWord(&reader);
        unitType->flags = dword(&reader);
        unitType->category = byte(&reader);
        unitType->icon = dword(&reader);
        const size_t len = byte(&reader);

        if ((len >= sizeof unitType->name) || !copyField(&reader, unitType->name.data(), len))
        {
            return false;
        }

        unitType->speed = binary::signedByte(&reader);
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

        unitType->shield_mode = byte(&reader);
        unitType->capacity = byte(&reader);
        unitType->limit = byte(&reader);
        unitType->price = binary::signedWord(&reader);

        for (auto & facing : unitType->facing)
        {
            facing = byte(&reader);
            unitType->combined_mask |= facing;
        }

        for (auto & damage : unitType->damage)
        {
            damage = dword(&reader);
        }

        for (auto & key : std::span{unitType->weapons}.first(unitType->count))
        {
            key = binary::signedWord(&reader);
        }

        if (!copyField(&reader, unitType->first.data(), unitType->count) ||
            !copyField(&reader, unitType->second.data(), unitType->count) ||
            !copyField(&reader, unitType->offsets.data(), unitType->count * sizeof unitType->offsets.front()))
        {
            return false;
        }

        unitType->split = binary::signedWord(&reader);
        unitType->mount.front() = binary::signedWord(&reader);
        unitType->mount.at(1) = binary::signedWord(&reader);

        if (!connectWeapons(*unitType, *catalog))
        {
            return false;
        }
    }

    return !reader.failed && (reader.left == 0U);
}

bool readDetachmentCards(Reader reader, CatalogStorage * catalog)
{
    constexpr size_t headerBytes = 13;
    constexpr size_t minimumCardBytes = 36;
    constexpr size_t reservedBytes = 5;
    const uint8_t * signature = take(&reader, headerBytes);
    catalog->detachmentCardCount = dword(&reader);

    if ((signature == nullptr) || (memcmp(signature, "SUPPORT", sizeof "SUPPORT") != 0) ||
        (catalog->detachmentCardCount == 0U) || (catalog->detachmentCardCount > reader.left / minimumCardBytes))
    {
        return false;
    }

    catalog->detachmentCardData.allocate(catalog->detachmentCardCount);
    catalog->detachmentCards = catalog->detachmentCardData.data();

    if (catalog->detachmentCards == nullptr)
    {
        return false;
    }

    const auto entries = catalog->unitTypeData.view();

    for (auto & entry : catalog->detachmentCardData.view())
    {
        DetachmentCard * card = &entry;
        card->key = binary::signedWord(&reader);
        card->flags = dword(&reader);

        for (auto & icon : card->icons)
        {
            icon = dword(&reader);
        }

        size_t len = byte(&reader);

        if ((len >= sizeof card->name) || !copyField(&reader, card->name.data(), len))
        {
            return false;
        }

        len = byte(&reader);

        if ((len >= sizeof card->category) || !copyField(&reader, card->category.data(), len))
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
            card->price += found->price;
        }
    }

    return !reader.failed && (reader.left == 0U);
}

} // namespace

bool loadCatalog(const char * root, CatalogStorage * catalog)
{
    CatalogStorage next{};
    Asset file;
    const auto load = [&](const char * path, auto decode)
    { return readAsset(root, path, &file) && decode(Reader{.p = file.bytes, .left = file.size, .failed = false}, &next); };

    if (!load("dat/weapon.dat", weapons) || !load("dat/unit.dat", readUnitTypes) ||
        !load("dat/support.dat", readDetachmentCards))
    {
        return false;
    }

    *catalog = std::move(next);
    return true;
}
