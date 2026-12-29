#pragma once

#include <span>

struct Catalogue;
struct Unit;

struct OptionalWeapon
{
    int key;
    int page;
};

struct WeaponSlot
{
    int x;
    int y;
    int initial;
    int layer;
    unsigned classes;
    std::span<const OptionalWeapon> options;
};

const WeaponSlot * weaponSlotOptions(int key, int weaponSlotIndex);
bool setSlotWeapon(const Catalogue * catalogue, Unit & unit, int weaponSlotIndex, int key);
bool validWeaponSlots(const Unit & unit);
