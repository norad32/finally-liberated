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
int visibleThreat(const MatchState * s, int side, const uint8_t * field);
const Weapon * unitWeapon(const Unit * unit, int slot);
[[nodiscard]] bool weaponDisabled(const Unit * unit, int slot);
[[nodiscard]] WeaponProfile weaponProfile(const Unit & unit, int bank);
void weaponBounds(const Unit * unit, int * maximum, int * minimum);
int plotRange(Map * map, const Unit * unit, int * bank);
storage::Buffer<uint8_t> createSight(int width, int height);
void targetSight(const Map * map, const Unit * unit, Position target, uint8_t * field);
void accumulateUnitSight(const Map * map, const Unit * units, int count, uint8_t * field);
void enemySight(const MatchState * s, int viewer, uint8_t * field);
int fieldPressure(const MatchState * s, int viewer, const uint8_t * field);
