#pragma once

#include <span>

struct Catalog;
struct Unit;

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
bool mountWeapon(const Catalog * catalog, Unit & unit, int slot, int key);
bool validMounts(const Unit & unit);
