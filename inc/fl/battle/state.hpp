#pragma once

#include "fl/battle/attack.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace game_limits
{

inline constexpr size_t blastSlots = 32;
inline constexpr size_t projectileSlots = 32;
inline constexpr size_t maxFallen = maxUnits * squadMembers;

} // namespace game_limits

namespace marker_state
{

inline constexpr int markerAbsent = -2;
inline constexpr int markerDue = -1; // Appears with the next step.
inline constexpr int markerDurationMs = 450;

} // namespace marker_state

struct Battle
{
    BattleTiming timing;
    int reviewMovement{};
    int reviewUses{};
    int reviewLosses{};
    int speed{};
    uint32_t step{}; // Animation steps since the battle began.
    int range{};
    int bank{};
    int markerTime{};
    int localDirection{};
    bool rotationPending{};
    bool localUndo{};
    bool cellOrder{};
    bool forceFields{};
    Position areaFocus{};
    bool finishingStep{};
    Timer phaseTimer;
    Timer animation;
    Timer music;
    BattlePhase phase;
    std::array<CloseCombatScore, 2> duel{};
    std::array<int, 2> combatant{};
    std::array<int, 2> poseTime{};
    std::array<Projectile, game_limits::projectileSlots> shots{};
    std::array<Projectile, game_limits::projectileSlots> trails{};
    std::array<Pulse, game_limits::maxUnits> pulses{};
    std::array<Push, game_limits::maxUnits> pushes{};
    int pulseCount{};
    int pushCount{};
    bool effectBusy{};
    uint32_t lastEffect{};
    int shotCount{};
    int volleyStart{};
    int trailCount{};
    bool reacting{};
    bool noSelection{};
    std::optional<int> outgoing; // The army that moved last, unless the battle was just loaded.
    bool skippedOpponents{};     // The turn came straight back to the same army.
    std::array<Fallen, game_limits::maxFallen> fallen{};
    std::array<uint16_t, game_limits::maxFallen> lossOrder{};
    int fallenCount{};
    int recordedCount{};
    std::array<Blast, game_limits::blastSlots> blasts{};
    int blastCount{};
    std::vector<Spark> sparks;
    std::vector<Fire> fires;
    bool impactForgotten{}; // The battle no longer waits for the shots in the air.
    int lastUnitIndex{};
    int lastMovement{};
    int lastUses{};
    bool routePreview{};
    Unit * sortie{};
    int priorSelection{-1};
    bool strikeUsed{};

    // The last target the AI rated for a later weapon, as a one-based unit ID. Only saves use it.
    uint32_t laterTarget{};
    bool thinking{};
    bool awaitingStart{};  // A card announces the next army.
    bool awaitingAnswer{}; // A prompt shows the result.
    const Unit * approached{};
};
