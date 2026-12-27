#pragma once

#include "fl/battle/grid.hpp"
#include "fl/buffer.hpp"
#include <cstdint>
#include <span>

struct Catalog;
struct Map;
struct MatchState;
struct Unit;
struct Weapon;

struct WeaponProfile
{
    int first;
    int end;
    int maximum;
    int minimum;
    bool indirect;
    bool anti_air;
    int bank; // The next bank with shots left, starting from the requested one.
};

struct MountOption
{
    int key;
    int page;
};

struct Mount
{
    int x;
    int y;
    int initial;
    int channel;
    unsigned classes;
    std::span<const MountOption> options;
};

const Mount * mountOptions(int key, int slot);
bool mountWeapon(const Catalog * catalog, Unit * unit, int slot, int key);
bool validMounts(const Unit * unit);
const Weapon * unitWeapon(const Unit * unit, int slot);
[[nodiscard]] WeaponProfile weaponProfile(const Unit & unit, int bank);
storage::Buffer<uint8_t> createSight(int width, int height);
