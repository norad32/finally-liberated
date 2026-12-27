#pragma once

#include "fl/buffer.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace unit_type_flag
{

inline constexpr uint32_t kindMask = 0xf0U;
inline constexpr uint32_t infantry = 0x10U;
inline constexpr uint32_t mounted = 0x30U;
inline constexpr uint32_t launcher = 0x50U;
inline constexpr uint32_t aircraft = 0x90U;
inline constexpr uint32_t criticalTable = 0x100U;
inline constexpr uint32_t configurable = 0x200U;
inline constexpr uint32_t wide = 0x800U;
inline constexpr uint32_t variableSpeed = 0x1000U;
inline constexpr uint32_t transport = 0x2000U;
inline constexpr uint32_t strikeCraft = 0x4000U;
inline constexpr uint32_t armoured = 0x8000U;
inline constexpr uint32_t closeCombatTrait = 0x10000U;
inline constexpr uint32_t moraleTrait = 0x20000U;
inline constexpr uint32_t noWreck = 0x80000U;
inline constexpr uint32_t moraleSupport = 0x20000000U;
inline constexpr uint32_t lowCost = 0x40000000U;
[[nodiscard]] constexpr int kind(uint32_t flags) noexcept
{
    return static_cast<int>((flags & kindMask) >> 4U);
}

} // namespace unit_type_flag

// The kinds returned by unit_type_flag::kind().
namespace unit_kind
{

inline constexpr int launcher = 5;
inline constexpr int heavyVehicle = 6;
inline constexpr int titan = 7;
inline constexpr int aircraft = 9;

} // namespace unit_kind

namespace weapon_flag
{

inline constexpr uint32_t antiAir = 0x10U;
inline constexpr uint32_t minimumRange = 0x20U;
inline constexpr uint32_t groupFire = 0x40U;
inline constexpr uint32_t indirect = 0x80U;
inline constexpr uint32_t closeCombat = 0x100U;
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

} // namespace unit_key

namespace weapon_key
{

inline constexpr int bubbleChukka = 1011;
inline constexpr int explosiveGutbuster = 1028;

} // namespace weapon_key

// Four packed nibbles store independent use and Snap Fire counters.
namespace weapon_bank
{

inline constexpr unsigned all = 0xffffU;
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

// Selection falls back to the fourth bank even if all weapons are spent.
[[nodiscard]] constexpr int selection(int uses) noexcept
{
    for (int bank = 0; bank < 3; bank++)
    {
        if (value(uses, bank) != 0)
        {
            return bank;
        }
    }

    return 3;
}

} // namespace weapon_bank

// What a shot does. Every other weapon fires an ordinary shot.
enum class WeaponEffect : uint8_t
{
    Shot,
    AreaShot,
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
    DestroyerRockets,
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
    int8_t multiplier;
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
                WeaponEffect::DestroyerRockets,
            };
            return number < effects.size() ? effects.at(number) : WeaponEffect::Shot;
        }

        return isIndirect() ? WeaponEffect::AreaShot : WeaponEffect::Shot;
    }

    [[nodiscard]] constexpr bool isSpecial() const noexcept { return (flags & weapon_flag::specialClass) != 0U; }

    // Also true for Barrage Missiles and Destroyer Rockets.
    [[nodiscard]] constexpr bool isIndirect() const noexcept { return (flags & weapon_flag::indirectClass) != 0U; }

    [[nodiscard]] constexpr bool needsLineOfSight() const noexcept
    {
        return (effect() != WeaponEffect::AreaShot) && ((flags & weapon_flag::indirect) == 0U);
    }
};

// UNIT.DAT defines shared statistics. A Unit owns the state of one deployment.
struct UnitType
{
    int16_t key;
    int16_t type;
    int16_t price;
    int16_t split;
    std::array<int16_t, 2> mount;
    std::array<int16_t, record_size::weaponSlots> weapons;
    uint32_t flags;
    uint32_t icon;
    std::array<uint32_t, record_size::damageEntries> damage;
    std::array<char, record_size::unitNameBytes> name;
    int8_t speed;
    int8_t movement;
    int8_t closeAssaultFactor;
    std::array<int8_t, record_size::weaponSlots> first;
    std::array<int8_t, record_size::weaponSlots> second;
    std::array<std::array<int8_t, 4>, record_size::weaponSlots> offsets;
    uint8_t category;
    std::array<std::array<uint8_t, record_size::armourRowBytes>, 4> armour;
    uint8_t voice;
    uint8_t count;
    uint8_t shield_mode;
    uint8_t capacity;
    uint8_t limit;
    std::array<uint8_t, record_size::directions> facing;
    uint8_t combined_mask;
    std::array<uint8_t, 2> range;
    std::array<const Weapon *, record_size::weaponSlots> weapon;
};

// One SUPPORT.DAT entry. A card can mix unit types, including squads and their transports.
struct DetachmentCard
{
    int16_t key;
    std::array<char, record_size::titleBytes> name;
    std::array<char, record_size::titleBytes> category;
    uint32_t flags;
    std::array<uint32_t, 3> icons;
    uint32_t type_mask;
    uint32_t class_mask;
    uint8_t experience;
    int price;
    int count;
    std::array<const UnitType *, record_size::unitsPerCard> unitTypes;
};

struct Catalog
{
    Weapon * weapons;
    UnitType * unitTypes;
    DetachmentCard * detachmentCards;
    size_t weapon_count;
    size_t unitTypeCount;
    size_t detachmentCardCount;
};

// Only the running application owns these arrays. Temporary game states
// copy the Catalog view, keeping weapon and unit type links stable across loads.
struct CatalogStorage : Catalog
{
    [[nodiscard]] const Catalog & asCatalog() const & noexcept { return *this; }
    [[nodiscard]] const Catalog & asCatalog() const && = delete;

    storage::Buffer<Weapon> weapon_data;
    storage::Buffer<UnitType> unitTypeData;
    storage::Buffer<DetachmentCard> detachmentCardData;
};

bool loadCatalog(const char * root, CatalogStorage * catalog);
const Weapon * findWeapon(const Catalog * catalog, int key);
const DetachmentCard * findDetachmentCard(const Catalog * catalog, int key);
