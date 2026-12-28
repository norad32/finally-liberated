#pragma once

#include "fl/io/reader.hpp"

namespace board
{

inline constexpr unsigned directionMask = 7U;
inline constexpr unsigned elevationMask = 0x70U;
inline constexpr unsigned setMask = 15U;
inline constexpr int firstFlatTile = 15;
inline constexpr int charge = 8;
inline constexpr int advancing = 0x30;
inline constexpr int charging = 0x50;
inline constexpr int defending = 0x60;
inline constexpr int wreck = 0x400;
inline constexpr int entrenched = 0x1000;
inline constexpr int diagonalCrossing = 8;
[[nodiscard]] constexpr int withFacing(int pose, int direction) noexcept
{
    return static_cast<int>((static_cast<unsigned>(pose) & ~directionMask) | static_cast<unsigned>(direction));
}
inline constexpr int tilePixels = 32;
inline constexpr int halfTile = tilePixels / 2;
inline constexpr int quarterTile = halfTile / 2;
inline constexpr int tileArea = tilePixels * tilePixels;
inline constexpr int fullZoom = 8;
inline constexpr int west = 6;
inline constexpr int wildcard = 35;
inline constexpr int fortress = 35;
inline constexpr int dieSides = 6;
inline constexpr int percent = 100;
inline constexpr int cruiseAltitude = 256;
inline constexpr int entrenchedPose = 0x804;
inline constexpr int stepDelayMs = 150;
inline constexpr unsigned terrainMask = 7U;
inline constexpr int elevationStep = 16;
[[nodiscard]] constexpr int risePixels(int slope) noexcept
{
    constexpr int halfStep = elevationStep / 2;

    if (slope == 1)
    {
        return -halfStep;
    }

    return slope == 2 ? halfStep : 0;
}
inline constexpr unsigned heightMask = 0xf0U;
inline constexpr unsigned inLineOfSight = 128U; // In a map filled by a sight or influence scan.

[[nodiscard]] constexpr int opposite(int facing) noexcept
{
    return static_cast<int>(static_cast<unsigned>(facing) ^ 4U);
}

[[nodiscard]] constexpr int standing(int direction) noexcept
{
    constexpr unsigned standingBit = 16U;
    return static_cast<int>(standingBit | static_cast<unsigned>(direction));
}

inline constexpr int openTerrain = 0;
inline constexpr int difficultTerrain = 1;
inline constexpr int roadTerrain = 2;
inline constexpr int impassableToVehicles = 3;
inline constexpr int impassableToFoot = 4;
inline constexpr int impassableTerrain = 5;
inline constexpr int buildingTerrain = 6;
inline constexpr int barrageTerrain = 7;

// The low three bits select a facing; higher bits carry pose flags.
[[nodiscard]] constexpr int facing(int pose) noexcept
{
    return binary::masked(pose, directionMask);
}
[[nodiscard]] constexpr int terrainKind(int terrain) noexcept
{
    return binary::masked(terrain, terrainMask);
}

} // namespace board
