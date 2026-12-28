#pragma once

#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <variant>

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

    [[nodiscard]] int wholeSteps() const { return std::max(std::abs(dx), std::abs(dy)) / travelStep; }
};

// A unit falls along a Flight. Each model takes the steps at its own pace.
struct Drop
{
    std::array<int, game_limits::squadMembers> steps{};
    std::array<int, game_limits::squadMembers> delay{1, 1, 1, 1, 1};
    std::array<int, game_limits::squadMembers> frame{};
};

struct BarrageShot
{
    int hops{}; // How often it goes on to another tile.
};

struct WarpShot
{
    int damage{}; // Of the last critical hit.
};

struct VortexShot
{
    bool offMap{};
    FieldSnapshot ground{};
};

struct PulsaShot
{
    bool offMap{};
};

struct FlameShot
{
    int step{};
    std::bitset<game_limits::maxUnits> burned; // Large units that the flame has already hit.
};

struct LiftBeam
{
    bool missed{};
    bool first{};
    bool last{};
    int collision{-1}; // The unit below the victim.
    int landingFacing{};
    int glowDelay{};
    int glowFrame{};
    std::optional<Drop> drop; // Set once the victim falls.
};

// Not a shot, but the time until a Weirdboy Tower explodes.
struct TowerOverload
{
};

// What only one kind of weapon needs.
using ShotData = std::variant<std::monostate, BarrageShot, WarpShot, VortexShot, PulsaShot, FlameShot, LiftBeam, TowerOverload>;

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
    bool redirected{};
    ShotData data;

    // The last beam of a Lifta-Droppa carries its victim.
    [[nodiscard]] bool isLifting() const
    {
        const auto * beam = std::get_if<LiftBeam>(&data);
        return (beam != nullptr) && beam->last;
    }

    [[nodiscard]] bool isFalling() const
    {
        const auto * beam = std::get_if<LiftBeam>(&data);
        return (beam != nullptr) && beam->drop;
    }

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
