#pragma once

struct Unit;
struct Weapon;

struct WeaponProfile
{
    int first;
    int end;
    int maximum;
    int minimum;
    bool indirect;
    bool antiAir;
    int bank; // The next bank with shots left, starting from the requested one.
};
const Weapon * unitWeapon(const Unit & unit, int slot);
[[nodiscard]] WeaponProfile weaponProfile(const Unit & unit, int bank);

[[nodiscard]] bool weaponDisabled(const Unit & unit, int slot);
void weaponBounds(const Unit & unit, int * maximum, int * minimum);
