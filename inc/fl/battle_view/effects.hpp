#pragma once

#include "fl/battle/effects.hpp"
#include <cstddef>
#include <vector>

struct Game;

struct VehicleBurst
{
    int frame{};
    int delay{};
    int cycles{};
};

struct VortexBurst
{
    int x{};
    int y{};
    VehicleBurst animation;
};

struct ShieldFlash
{
    static constexpr int depth = 20;
    static constexpr size_t frames = 6;
    static constexpr int dragster = 2;
    int unitIndex;
    int bank;
    int frame;
    int delay;
};

struct Cloud
{
    int x;
    int y;
    int height;
    int action;
    int frame;
    int delay;
};

struct Smoke
{
    int x;
    int y;
    int height;
    int direction;
    int frame;
    int remaining;
    int sheet;
};

struct HullSmoke
{
    int unitIndex{};
    int dx{};
    int dy{};
    int depth{};
    int frame{};
    int delay{};
    int cycles{};
    int channel{-1};
    bool bursting{};
};

struct WreckFire
{
    int fallenIndex{};
    VehicleBurst animation;
};

struct DoomedVehicle
{
    int unitIndex{};
    int fallenIndex{};
};

struct BattleEffects
{
    std::vector<ShieldFlash> shields;
    std::vector<HullSmoke> hullSmoke;
    std::vector<Cloud> dust;
    std::vector<Smoke> smoke;
    std::vector<Blast> explosions;
    std::vector<WreckFire> wreckFires;
    std::vector<VortexBurst> vortexBursts;
    std::vector<DoomedVehicle> doomed; // Their parts explode at the end of the tick.

    [[nodiscard]] bool active() const
    {
        return !shields.empty() || !hullSmoke.empty() || !dust.empty() || !smoke.empty() || !explosions.empty() ||
               !wreckFires.empty() || !vortexBursts.empty();
    }
};

namespace battle_effects
{

void listen(Game & game); // Shows an effect for each battle event.
void beforePulses(const Game & game, int elapsed);
void afterPulses(Game & game, int elapsed);
void afterShots(Game & game);
void advance(Game & game, int elapsed); // All of these, with the fields and shots in between.

} // namespace battle_effects
