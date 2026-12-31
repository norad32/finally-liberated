#pragma once

#include "fl/buffer.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

enum class UnitClass : uint8_t
{
    Infantry = 1,
    LightVehicle = 2, // No unit of the game is one.
    Cavalry = 3,
    Walker = 4, // Knight or Stomper.
    Vehicle = 5,
    SuperHeavy = 6,
    Titan = 7, // Or Gargant.
    Bike = 8,
    Flyer = 9,
};

namespace shield_type
{

inline constexpr uint8_t voidShield = 1;
inline constexpr uint8_t kustomForceField = 4;

} // namespace shield_type

namespace unit_type_flag
{

inline constexpr uint32_t classMask = 0xf0U;
inline constexpr uint32_t infantry = 0x10U;
inline constexpr uint32_t cavalry = 0x30U;
inline constexpr uint32_t vehicle = 0x50U;
inline constexpr uint32_t flyer = 0x90U;
inline constexpr uint32_t criticalTable = 0x100U;
inline constexpr uint32_t hasOptionalWeapons = 0x200U;
inline constexpr uint32_t wide = 0x800U;
inline constexpr uint32_t variableMovementRate = 0x1000U;
inline constexpr uint32_t transport = 0x2000U;
inline constexpr uint32_t strikeCraft = 0x4000U;
inline constexpr uint32_t armoured = 0x8000U;
inline constexpr uint32_t closeCombatTrait = 0x10000U;
inline constexpr uint32_t moraleTrait = 0x20000U;
inline constexpr uint32_t hitsWithSecondWeapon = 0x40000U; // In Close Combat.
inline constexpr uint32_t noWreck = 0x80000U;
inline constexpr uint32_t moraleSupport = 0x20000000U;
inline constexpr uint32_t lowCost = 0x40000000U;

} // namespace unit_type_flag

namespace weapon_flag
{

inline constexpr uint32_t antiAir = 0x10U;
inline constexpr uint32_t minimumRange = 0x20U;
inline constexpr uint32_t groupFire = 0x40U;
inline constexpr uint32_t indirect = 0x80U;
inline constexpr uint32_t closeCombat = 0x100U;
inline constexpr uint32_t reloads = 0x4000000U; // Fires every second turn.
inline constexpr uint32_t ignoresCover = 0x8000000U;

inline constexpr uint32_t indirectClass = 0x20000000U;
inline constexpr uint32_t effectClass = 0x40000000U;
inline constexpr uint32_t specialClass = 0x80000000U;

// Selects a weapon within its class.
inline constexpr uint32_t numberMask = 0xfU;
inline constexpr uint32_t liftaDroppa = 11U;
inline constexpr uint32_t weirdboyTower = 12U;
inline constexpr uint32_t kustomKannon = 13U;

} // namespace weapon_flag

// Units and weapons with rules of their own.
namespace unit_key
{

inline constexpr int deathstrike = 1106;
inline constexpr int warhound = 1500;
inline constexpr int warlord = 1504;
inline constexpr int dragster = 3120;
inline constexpr int wildboyz = 3224;
inline constexpr int weirdboyTower = 3128;

} // namespace unit_key

namespace weapon_key
{

inline constexpr int bubbleChukka = 1011;
inline constexpr int gutbusterExplosion = 1028;
inline constexpr int pulsaRokkit = 1052;

} // namespace weapon_key

// Four packed nibbles store independent use and Snap Fire counters.
namespace weapon_bank
{

inline constexpr unsigned all = 0xffffU;
inline constexpr int primary = 0;
inline constexpr int secondary = 1;
inline constexpr int oneShot = 2;
inline constexpr int tertiary = 3;
inline constexpr int banks = 4;
inline constexpr unsigned nibble = 15U;
[[nodiscard]] constexpr unsigned shift(int bank) noexcept
{
    return 4U * static_cast<unsigned>(bank);
}
[[nodiscard]] constexpr unsigned mask(int bank) noexcept
{
    return nibble << shift(bank);
}
[[nodiscard]] constexpr int value(int packed, int bank) noexcept
{
    return static_cast<int>((static_cast<unsigned>(packed) >> shift(bank)) & nibble);
}
[[nodiscard]] constexpr int cost(int bank) noexcept
{
    return static_cast<int>(1U << shift(bank));
}

// Selection falls back to the Tertiary bank even if all weapons are spent.
[[nodiscard]] constexpr int selection(int shotsRemaining) noexcept
{
    for (int bank = primary; bank < tertiary; bank++)
    {
        if (value(shotsRemaining, bank) != 0)
        {
            return bank;
        }
    }

    return tertiary;
}

} // namespace weapon_bank

// What a shot does. Every other weapon fires an ordinary shot.
enum class WeaponEffect : uint8_t
{
    Shot,
    Barrage,
    PulsaRokkit,
    BarrageMissile,
    WarpMissile,
    VortexMissile,
    LiftaDroppa,
    KustomKannon,
    WeirdboyTower,
    BubbleChukka,
    Flame,
    Snapper,
    DestruktorRokkits,
};

struct Weapon
{
    int16_t key;
    int16_t sound;
    int16_t primary;
    int16_t secondary;
    uint32_t flags;
    uint8_t range;
    int8_t penetration;
    int8_t rateOfFire;
    std::array<char, record_size::weaponNameBytes> name;

    [[nodiscard]] constexpr WeaponEffect effect() const noexcept
    {
        if (key == weapon_key::bubbleChukka)
        {
            return WeaponEffect::BubbleChukka;
        }

        const uint32_t number = flags & weapon_flag::numberMask;

        if ((flags & weapon_flag::effectClass) != 0U)
        {
            switch (number)
            {
                case weapon_flag::liftaDroppa:
                    return WeaponEffect::LiftaDroppa;
                case weapon_flag::weirdboyTower:
                    return WeaponEffect::WeirdboyTower;
                case weapon_flag::kustomKannon:
                    return WeaponEffect::KustomKannon;
                default:
                    return WeaponEffect::Shot;
            }
        }

        if (isSpecial())
        {
            constexpr std::array effects = {
                WeaponEffect::PulsaRokkit,
                WeaponEffect::BarrageMissile,
                WeaponEffect::WarpMissile,
                WeaponEffect::Flame,
                WeaponEffect::VortexMissile,
                WeaponEffect::Snapper,
                WeaponEffect::DestruktorRokkits,
            };
            return number < effects.size() ? effects.at(number) : WeaponEffect::Shot;
        }

        return isIndirect() ? WeaponEffect::Barrage : WeaponEffect::Shot;
    }

    [[nodiscard]] constexpr int minimumRange() const noexcept
    {
        if ((flags & weapon_flag::minimumRange) == 0U)
        {
            return 0;
        }

        return key == weapon_key::pulsaRokkit ? 12 : range / 4;
    }

    [[nodiscard]] constexpr bool isSpecial() const noexcept { return (flags & weapon_flag::specialClass) != 0U; }

    // Also true for Barrage Missiles and Destruktor Rokkits.
    [[nodiscard]] constexpr bool isIndirect() const noexcept { return (flags & weapon_flag::indirectClass) != 0U; }

    [[nodiscard]] constexpr bool isMissile() const noexcept
    {
        return (effect() == WeaponEffect::BarrageMissile) || (effect() == WeaponEffect::WarpMissile) ||
               (effect() == WeaponEffect::VortexMissile);
    }

    [[nodiscard]] constexpr bool needsLineOfSight() const noexcept
    {
        return (effect() != WeaponEffect::Barrage) && ((flags & weapon_flag::indirect) == 0U);
    }
};

// UNIT.DAT defines shared statistics. A Unit owns the state of one deployment.
struct UnitType
{
    int16_t key;
    int16_t auxiliarySpriteKey;
    int16_t cost;
    int16_t split;
    std::array<int16_t, 2> lastBankStarts;
    std::array<int16_t, record_size::weaponSlots> weapons;
    uint32_t flags;
    uint32_t icon;
    std::array<uint32_t, record_size::damageEntries> damage;
    std::array<char, record_size::unitNameBytes> name;
    int8_t halfMovementRate;
    int8_t movement;
    int8_t closeAssaultFactor;
    std::array<int8_t, record_size::weaponSlots> weaponsInSlot;
    std::array<int8_t, record_size::weaponSlots> baseHitChance;
    std::array<std::array<int8_t, 4>, record_size::weaponSlots> offsets;
    uint8_t transportCapacity;
    std::array<std::array<uint8_t, record_size::armourRowBytes>, 4> armour;
    uint8_t voice;
    uint8_t count;
    uint8_t shieldType;
    uint8_t shields;
    uint8_t hits;
    std::array<uint8_t, record_size::directions> footprintByFacing;
    uint8_t combinedFootprint;
    std::array<uint8_t, 2> range;
    std::array<const Weapon *, record_size::weaponSlots> weapon;

    [[nodiscard]] constexpr UnitClass unitClass() const
    {
        return static_cast<UnitClass>((flags & unit_type_flag::classMask) >> 4U);
    }

    // Several squad members on one tile.
    [[nodiscard]] constexpr bool isSquad() const
    {
        return (unitClass() == UnitClass::Infantry) || (unitClass() == UnitClass::Cavalry) || (unitClass() == UnitClass::Bike);
    }

    // The first weapon slot of a bank, or zero if there is no such bank.
    [[nodiscard]] constexpr int firstWeaponSlot(int bank) const
    {
        const std::array<int, 4> weaponSlotIndices{0, split, lastBankStarts.front(), lastBankStarts.at(1)};
        return weaponSlotIndices.at(bank);
    }

    [[nodiscard]] constexpr bool hasAlternateWeaponSlot() const
    {
        const int first = lastBankStarts.front();
        const int end = lastBankStarts.back() != 0 ? lastBankStarts.back() : count;
        return (first > 0) && (first + 1 < end) && (first + 1 < count);
    }

    [[nodiscard]] constexpr bool isInfantry() const { return unitClass() == UnitClass::Infantry; }
    [[nodiscard]] constexpr bool isWide() const { return (flags & unit_type_flag::wide) != 0U; } // Covers more than one tile.
};

// One SUPPORT.DAT entry. A card can mix unit types, including squads and their transports.
struct DetachmentCard
{
    int16_t key;
    std::array<char, record_size::titleBytes> name;
    std::array<char, record_size::titleBytes> category;
    uint32_t flags;
    std::array<uint32_t, 3> icons;
    uint32_t nationality;
    uint32_t class_mask;
    uint8_t experience;
    int cost;
    int count;
    std::array<const UnitType *, record_size::unitsPerCard> unitTypes;
};

struct Catalogue
{
    Weapon * weapons;
    UnitType * unitTypes;
    DetachmentCard * detachmentCards;
    size_t weapon_count;
    size_t unitTypeCount;
    size_t detachmentCardCount;
};

// Only the running application owns these arrays. Temporary game states
// copy the Catalogue view, keeping weapon and unit type links stable across loads.
struct CatalogueStorage : Catalogue
{
    [[nodiscard]] const Catalogue & asCatalogue() const & noexcept { return *this; }
    [[nodiscard]] const Catalogue & asCatalogue() const && = delete;

    storage::Buffer<Weapon> weapon_data;
    storage::Buffer<UnitType> unitTypeData;
    storage::Buffer<DetachmentCard> detachmentCardData;
};

bool loadCatalogue(const char * root, CatalogueStorage * catalogue);
const Weapon * findWeapon(const Catalogue * catalogue, int key);
const DetachmentCard * findDetachmentCard(const Catalogue * catalogue, int key);
