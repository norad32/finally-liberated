#pragma once

#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <list>
#include <memory>
#include <numeric>
#include <span>

struct UnitType;

template <size_t Frames>
struct FrameTimes
{
    std::array<int, Frames> ms{};
    int count{};
    unsigned marks{}; // Bit n is set if there is a mark after n frames.

    [[nodiscard]] int total() const
    {
        const auto used = std::span{ms}.first(static_cast<size_t>(count));
        return std::accumulate(used.begin(), used.end(), 0);
    }
};

struct MissileTiming
{
    int key{};
    std::array<FrameTimes<missile_art::missileFrames>, record_size::directions> flight{};
};

// One animation step and how far it moves the sprite.
struct MotionStep
{
    int ms{};
    int dx{};
    int dy{};
};

struct MotionSteps
{
    static constexpr size_t maxSteps = 8;
    std::array<MotionStep, maxSteps> steps{};
    int count{};
};

struct CrashStep
{
    int ms{};
    int dy{};
    int depth{};
    int shadowDy{};
    int shadowDepth{};
};

struct UnitTiming
{
    static constexpr size_t actionFrames = 8;
    static constexpr size_t idleBanks = 9;
    using Directions = std::array<FrameTimes<actionFrames>, record_size::directions>;
    const UnitType * unitType{};
    std::array<Directions, 3> recoil{};
    std::array<Directions, 2> dugInRecoil{};
    Directions charge{};                     // Only units that load up before a shot.
    std::array<Directions, 2> closeCombat{}; // The second one is for dug-in units. Weapons sound at the marks.
    using Motion = std::array<MotionSteps, record_size::directions>;
    Motion walk{};
    std::array<Motion, 3> drive{};                                                    // Level, uphill and downhill
    std::array<std::array<MotionStep, record_size::directions>, 2> altitude{};        // Up and down
    std::array<std::array<CrashStep, actionFrames>, record_size::directions> crash{}; // One round per altitude level.
    std::array<MotionStep, idleBanks * actionFrames> idle{};
    std::array<int, idleBanks> idleStart{};
    std::array<int, idleBanks> idleCount{};
    Directions dugIn{};
    FrameTimes<idleBanks> dig{};
    int channels{};                      // Separately drawn parts of a vehicle.
    std::unique_ptr<UnitTiming> members; // Null if they move like their leader.
};

[[nodiscard]] inline const UnitTiming & memberTiming(const UnitTiming * timing, int member)
{
    return (member != 4) && timing->members ? *timing->members : *timing;
}

[[nodiscard]] inline const MotionSteps & walkingSteps(const UnitTiming & timing, int action)
{
    constexpr unsigned climbing = 0x2000U;
    constexpr unsigned descending = 0x4000U;
    const auto heading = static_cast<size_t>(board::heading(action));

    if (binary::masked(action, climbing) != 0)
    {
        return timing.drive.at(1).at(heading);
    }

    if (binary::masked(action, descending) != 0)
    {
        return timing.drive.at(2).at(heading);
    }

    return timing.walk.at(heading);
}

// Loaded from the artwork. In the original, animations decide when a shot lands or a unit arrives.
struct BattleTiming
{
    std::array<MissileTiming, missile_art::missileSheets> missiles{};
    std::list<UnitTiming> units;
    static constexpr size_t fieldFrames = 24;
    static constexpr size_t fieldSheets = 6;
    std::array<FrameTimes<fieldFrames>, fieldSheets> pulse{};
    std::array<FrameTimes<fieldFrames>, 3> vortex{};
    static constexpr size_t fireFrames = 7;
    int flameSheet{-1}; // The entry in missiles for the tip of a flame.
    FrameTimes<fireFrames> fire{};
    std::array<FrameTimes<fireFrames>, 3> embers{};
    std::array<FrameTimes<fieldFrames>, 2> spark{}; // Glowing and flying.
    FrameTimes<missile_art::blastFrames> blast{};
    std::array<FrameTimes<2>, 2> liftBeam{}; // For small and wide units.
};
