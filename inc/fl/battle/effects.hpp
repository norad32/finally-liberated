#pragma once

#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>

struct Weapon;

namespace game_limits
{

inline constexpr size_t pulseCells = 25;

} // namespace game_limits

namespace combat
{

enum class ImpactResult : uint8_t
{
    None,
    Deflected,
    Intercepted,
    Stopped,
    Penetrated,
};

} // namespace combat

struct FieldSnapshot
{
    std::array<uint8_t, game_limits::pulseCells> terrain{};
    std::array<uint8_t, game_limits::pulseCells> height{};
};

// Moves in equal steps. The projected height changes evenly on the way.
struct Flight
{
    static constexpr int shotStep = 20;
    static constexpr int pulseStep = 25;
    static constexpr int dropStep = 15;
    static constexpr int flameStep = 30;
    int x{};
    int y{};
    int dx{};
    int dy{};
    int frame{};
    int delay{};     // Before the first step.
    int remaining{}; // Until the next step.
    int sheet{};
    int angle{};
    int steps{};
    int height{};
    int endHeight{board::elevationStep / 2};
    int travelStep{shotStep};
};

// A unit falls along a Flight. Each model takes the steps at its own pace.
struct Drop
{
    std::array<int, game_limits::squadMembers> steps{};
    std::array<int, game_limits::squadMembers> delay{1, 1, 1, 1, 1};
    std::array<int, game_limits::squadMembers> frame{};
};

struct Projectile
{
    const Weapon * weapon{};
    int source{};
    int target{};
    combat::ImpactResult result{};
    // Penetrating hits. Only squads can take more than one.
    int hits{};
    int area{};
    Position cell{};
    Flight flight{};
    int collision{};
    int landingFacing{};
    bool missedBeam{};
    bool firstBeam{};
    bool lift{};
    bool redirected{};
    bool overload{}; // Not a shot: the time until a Weirdboy Tower explodes.
    bool clipped{};
    int payload{};
    FieldSnapshot snapshot{};
    std::bitset<game_limits::maxUnits> burned; // Large units that a flame has already hit.
    int beamDelay{};
    int beamFrame{};
    std::optional<Drop> drop; // Set once a lifted unit falls.

    void land(combat::ImpactResult impact)
    {
        result = impact;
        hits = static_cast<int>(impact == combat::ImpactResult::Penetrated);
    }
};

// Left behind by a flame. Turns to embers.
struct Fire
{
    int x{};
    int y{};
    bool embers{};
    int action{};
    int frame{};
    int delay{};
    int cycles{1};
};

// Glows at a unit, then flies to the Weirdboy Tower that the unit powers.
struct Spark
{
    static constexpr int hidden = -1;
    Position tower{};
    bool flying{};
    int frame{hidden};
    int delay{};
    Flight flight{};
};

namespace missile_art
{

inline constexpr int missileSheets = 32;
inline constexpr int missileFrames = 5;
inline constexpr int blastFrames = 5;

} // namespace missile_art

struct Fallen
{
    int key;
    int frame;
    int x;
    int y;
    Position cell;
    bool inSquad;
    bool closeCombatBurst;
    int fallingMs;
    int crashingUnit; // One-based until touchdown; zero for persisted wrecks.
    int crashFrame;
    int crashSteps;
    int crashDepth;
    int shadowY;
    int shadowDepth;
};

struct Blast
{
    int x;
    int y;
    int frame;
    int remaining;
};

enum class PulsePhase : uint8_t
{
    Touchdown,
    Detonate,
    Expanding,
    Drifting,
    Expiring,
    Settling,
    Dormant,
    Armed,
};

struct Pulse
{
    const Weapon * weapon{};
    Position center{};
    int owner{};
    int state{};
    int radius{};
    int direction{};
    FieldSnapshot snapshot{};
    bool vortex{};
    Flight drift{};
    bool marked{};
    PulsePhase phase{};
    int action{};
    int frame{};
    int delay{};
};

struct Push
{
    const Weapon * weapon{};
    int state{};
    int distance{};
    int hit{};
    int impactRoll{};
    int heading{};
    int pause{};
    Position from{};
    Flight flight{};
    std::optional<Drop> drop; // Set once the unit moves.
};
