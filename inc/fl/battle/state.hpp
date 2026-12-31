#pragma once

#include "fl/battle/attack.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace game_limits
{

inline constexpr size_t blastSlots = 32;
inline constexpr size_t projectileSlots = 32;
inline constexpr size_t maxLosses = maxUnits * squadMembers;

} // namespace game_limits

namespace marker_state
{

inline constexpr int markerAbsent = -2;
inline constexpr int markerDue = -1;
inline constexpr int markerDurationMs = 450;

} // namespace marker_state

namespace range_overlay
{

inline constexpr int none = 0;
inline constexpr int fieldOfMovement = 1;
inline constexpr int fieldOfFire = 2;

} // namespace range_overlay

struct BattleCheats
{
    std::string letters;
    bool eyeOfTerror{};
    bool cleansingFire{};
    bool whiteDwarf{};
};

struct Battle
{
    BattleCheats cheats;
    BattleTiming timing;
    int reviewMovementPoints{};
    int reviewShotsRemaining{};
    int reviewLosses{};
    int speed{};
    uint32_t step{};
    int rangeOverlay{};
    int bank{};
    int markerTime{};
    int localFacing{};
    bool rotationPending{};
    bool localUndo{};
    bool locationOrder{};
    bool deflectorShields{};
    Position areaFocus{};
    bool finishingStep{};
    Timer activityTimer;
    Timer animation;
    Timer music;
    BattleActivityState activity;
    std::array<CloseCombatScore, 2> closeCombatScores{};
    std::array<int, 2> combatant{};
    std::array<int, 2> poseTime{};
    std::array<Projectile, game_limits::projectileSlots> shots{};
    std::array<Projectile, game_limits::projectileSlots> trails{};
    std::array<MovingBarrage, game_limits::maxUnits> movingBarrages{};
    std::array<Push, game_limits::maxUnits> pushes{};
    int movingBarrageCount{};
    int pushCount{};
    bool effectBusy{};
    uint32_t lastEffect{};
    int shotCount{};
    int volleyStart{};
    int trailCount{};
    bool reacting{};
    bool noSelection{};
    std::optional<int> outgoing;
    bool skippedOpponents{};
    std::array<Loss, game_limits::maxLosses> losses{};
    std::array<uint16_t, game_limits::maxLosses> lossOrder{};
    int lossCount{};
    int recordedCount{};
    std::array<Blast, game_limits::blastSlots> blasts{};
    int blastCount{};
    std::vector<Spark> sparks;
    std::vector<Fire> fires;
    bool impactForgotten{};
    int lastUnitIndex{};
    int lastMovementPoints{};
    int lastShotsRemaining{};
    bool routePreview{};
    Unit * airStrikeUnit{};
    int priorSelection{-1};
    bool airStrikeUsed{};

    // The last target the AI rated for a later weapon, as a one-based unit ID. Only saves use it.
    uint32_t laterTarget{};
    bool thinking{};
    bool awaitingStart{};
    bool awaitingAnswer{};
    const Unit * approached{};
};
