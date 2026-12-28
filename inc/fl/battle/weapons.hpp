#pragma once

struct Unit;
struct Weapon;

struct WeaponBank
{
    int first;
    int end;
    int maximum;
    int minimum;
    bool indirect;
    bool antiAir;
    int bank;
};
const Weapon * unitWeapon(const Unit & unit, int weaponSlotIndex);
[[nodiscard]] WeaponBank weaponBank(const Unit & unit, int bank);

[[nodiscard]] bool weaponDisabled(const Unit & unit, int weaponSlotIndex);
void weaponBounds(const Unit & unit, int * maximum, int * minimum);
