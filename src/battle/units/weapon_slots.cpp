#include "fl/battle/weapon_slots.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <cstdint>
#include <utility>

/* The weapon slot index in a set of optional weapons and the layer in its SET are independent. Keep the
   choices shared by the editor and save reader. */
const WeaponSlot * weaponSlotOptions(int key, int weaponSlotIndex)
{
    static const std::array<OptionalWeapon, 4> missiles = {
        {{.key = 1003, .page = 0}, {.key = 1072, .page = 0}, {.key = 1069, .page = 0}, {}},
    };
    static const std::array<OptionalWeapon, 6> scout = {
        {
            {.key = 1070, .page = 3574},
            {.key = 1045, .page = 3570},
            {.key = 1067, .page = 3573},
            {.key = 1031, .page = 3572},
            {.key = 1048, .page = 3569},
            {},
        },
    };
    static const std::array<OptionalWeapon, 4> fists = {
        {
            {.key = 1037, .page = 3578},
            {.key = 1014, .page = 3566},
            {.key = 1051, .page = 3565},
            {},
        },
    };
    static const std::array<OptionalWeapon, 4> warlordFists = {
        {
            {.key = 1014, .page = 3566},
            {.key = 1051, .page = 3565},
            {.key = 1037, .page = 3578},
            {},
        },
    };
    static const std::array<OptionalWeapon, 11> reaver = {
        {
            {.key = 1070, .page = 3574},
            {.key = 1045, .page = 3570},
            {.key = 1068, .page = 3567},
            {.key = 1053, .page = 3567},
            {.key = 1036, .page = 3573},
            {.key = 1067, .page = 3573},
            {.key = 1031, .page = 3572},
            {.key = 1041, .page = 3572},
            {.key = 1023, .page = 3571},
            {.key = 1048, .page = 3569},
            {},
        },
    };
    static const std::array<OptionalWeapon, 15> warlord = {
        {
            {.key = 1070, .page = 3574},
            {.key = 1045, .page = 3570},
            {.key = 1068, .page = 3567},
            {.key = 1053, .page = 3567},
            {.key = 1036, .page = 3573},
            {.key = 1067, .page = 3573},
            {.key = 1031, .page = 3572},
            {.key = 1041, .page = 3572},
            {.key = 1023, .page = 3571},
            {.key = 1049, .page = 3569},
            {.key = 1050, .page = 3569},
            {.key = 1003, .page = 3576},
            {.key = 1069, .page = 3568},
            {.key = 1071, .page = 3577},
            {},
        },
    };
    static const std::array<OptionalWeapon, 4> great = {
        {
            {.key = 1054, .page = 3558},
            {.key = 1040, .page = 3557},
            {.key = 1024, .page = 3557},
            {},
        },
    };
    static const std::array<OptionalWeapon, 4> slasher = {
        {
            {.key = 1015, .page = 3553},
            {.key = 1062, .page = 3551},
            {.key = 1020, .page = 3552},
            {},
        },
    };
    struct WeaponSlotLayout
    {
        int chassis{};
        std::array<WeaponSlot, 4> weaponSlots{};
    };
    static const auto layouts = std::to_array<WeaponSlotLayout>({
        {
            .chassis = unit_key::deathstrike,
            .weaponSlots = {{{.x = 112, .y = 100, .initial = 1003, .layer = -1, .classes = 0x80000, .options = missiles}}},
        },
        {
            .chassis = unit_key::warhound,
            .weaponSlots =
                {
                    {
                        {.x = 52, .y = 170, .initial = 1067, .layer = 2, .classes = 0x50000, .options = scout},
                        {.x = 172, .y = 200, .initial = 1067, .layer = 3, .classes = 0x50000, .options = scout},
                    },
                },
        },
        {
            .chassis = 1502,
            .weaponSlots =
                {
                    {
                        {.x = 172, .y = 200, .initial = 1036, .layer = 3, .classes = 0x50000, .options = reaver},
                        {.x = 52, .y = 170, .initial = 1014, .layer = 2, .classes = 0x20000, .options = fists},
                        {.x = 112, .y = 100, .initial = 1045, .layer = 4, .classes = 0x190000, .options = reaver},
                    },
                },
        },
        {
            .chassis = unit_key::warlord,
            .weaponSlots =
                {
                    {
                        {.x = 172, .y = 170, .initial = 1036, .layer = 3, .classes = 0x50000, .options = warlord},
                        {.x = 52, .y = 200, .initial = 1014, .layer = 2, .classes = 0x20000, .options = warlordFists},
                        {.x = 172, .y = 110, .initial = 1045, .layer = 5, .classes = 0x110000, .options = warlord},
                        {.x = 52, .y = 140, .initial = 1069, .layer = 4, .classes = 0x80000, .options = warlord},
                    },
                },
        },
        {
            .chassis = 3502,
            .weaponSlots = {{{.x = 112, .y = 100, .initial = 1040, .layer = 6, .classes = 0x20000, .options = great}}},
        },
        {
            .chassis = 3504,
            .weaponSlots = {{{.x = 172, .y = 200, .initial = 1062, .layer = 5, .classes = 0x50000, .options = slasher}}},
        },
    });

    if (static_cast<unsigned>(weaponSlotIndex) >= 4)
    {
        return nullptr;
    }

    for (const auto & layout : layouts)
    {
        if (layout.chassis != key)
        {
            continue;
        }

        const WeaponSlot * weaponSlot = &layout.weaponSlots.at(weaponSlotIndex);
        return !weaponSlot->options.empty() ? weaponSlot : nullptr;
    }

    return nullptr;
}

namespace
{

const OptionalWeapon * choice(const UnitType & unitType, int weaponSlotIndex, const Weapon * gun, int * layer)
{
    if ((gun == nullptr) || ((unitType.flags & unit_type_flag::hasOptionalWeapons) == 0U) || (weaponSlotIndex < 0) ||
        std::cmp_greater_equal(weaponSlotIndex, unitType.count) || (unitType.weapons.at(weaponSlotIndex) != -1))
    {
        return nullptr;
    }

    /* Deathstrike has no first weapon. Compact selectable weapon slots so its Secondary bank uses editor
       button zero. */
    int button = 0;

    for (int i = 0; i < weaponSlotIndex; i++)
    {
        button += static_cast<int>(unitType.weapons.at(i) == -1);
    }

    const WeaponSlot * weaponSlot = weaponSlotOptions(unitType.key, button);

    if ((weaponSlot == nullptr) || ((gun->flags & weaponSlot->classes) == 0U))
    {
        return nullptr;
    }

    *layer = weaponSlot->layer;

    for (const auto & option : weaponSlot->options)
    {
        if (option.key == 0)
        {
            break;
        }

        if (option.key == gun->key)
        {
            return &option;
        }
    }

    return nullptr;
}

} // namespace

bool setSlotWeapon(const Catalogue * catalogue, Unit & unit, int weaponSlotIndex, int key)
{
    int layer{};
    const Weapon * gun = findWeapon(catalogue, key);
    const OptionalWeapon * option = choice(*unit.unitType, weaponSlotIndex, gun, &layer);

    if (option == nullptr)
    {
        return false;
    }

    if (layer < 0)
    {
        unit.replacement = gun;
    }
    else
    {
        unit.weaponSlots.at(weaponSlotIndex) = gun;
        unit.pages.at(layer) = static_cast<int16_t>(option->page);
    }

    return true;
}

bool validWeaponSlots(const Unit & unit)
{
    const UnitType * unitType = unit.unitType;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if (unit.quantity.at(i) != unitType->weaponsInSlot.at(i))
        {
            return false;
        }

        if (unitType->weapons.at(i) != -1)
        {
            if (unit.weaponSlots.at(i) != unitType->weapon.at(i))
            {
                return false;
            }

            continue;
        }

        if (unit.weaponSlots.at(i) == nullptr)
        {
            return false;
        }

        int layer{};
        const OptionalWeapon * option = choice(*unitType, i, unit.weaponSlots.at(i), &layer);

        if ((option == nullptr) || (layer < 0) || (unit.pages.at(layer) != option->page))
        {
            return false;
        }
    }

    return true;
}
