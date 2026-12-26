#pragma once

#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

struct Weapon;

namespace game_limits
{

inline constexpr size_t pulseCells = 25;

} // namespace game_limits

enum class Missile : uint8_t
{
    None,
    Barrage,
    Warp,
    Vortex,
};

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
    std::array<uint8_t, game_limits::pulseCells> terrain;
    std::array<uint8_t, game_limits::pulseCells> height;
};

struct Projectile
{
    static constexpr int flightStep = 20;
    static constexpr int pulseStep = 25;
    const Weapon * weapon;
    int source;
    int target;
    int remaining;
    combat::ImpactResult result;
    // Penetrating hits. Only squads can take more than one.
    int hits;
    int area;
    Position cell;
    int x;
    int y;
    int dx;
    int dy;
    int frame;
    int delay;
    int sheet;
    int angle;
    int steps;
    int height;
    int collision;
    int landing_facing;
    bool missed_beam;
    bool first_beam;
    bool lift;
    bool dropping;
    bool redirected;
    bool pulsa;
    bool clipped;
    Missile missile;
    int payload;
    int endHeight;
    int travelStep;
    FieldSnapshot snapshot;
    int beam_delay;
    int beam_frame;
    std::array<int, game_limits::squadMembers> drop_steps;
    std::array<int, game_limits::squadMembers> drop_delay;
    std::array<int, game_limits::squadMembers> drop_frame;

    void land(combat::ImpactResult impact)
    {
        result = impact;
        hits = static_cast<int>(impact == combat::ImpactResult::Penetrated);
    }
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
    bool in_squad;
    bool closeCombatBurst;
    int falling_ms;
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
    const Weapon * weapon;
    Position center;
    int owner;
    int state;
    int radius;
    int direction;
    FieldSnapshot snapshot;
    bool vortex;
    Projectile drift;
    bool marked;
    PulsePhase phase;
    int action;
    int frame;
    int delay;
};

struct Push
{
    const Weapon * weapon;
    int state;
    int distance;
    int hit;
    int impactRoll;
    int heading;
    int pause;
    Projectile motion;
};
