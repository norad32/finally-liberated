#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/combat_rules.hpp" // IWYU pragma: export
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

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
    int review_movement{};
    int review_uses{};
    int review_losses{};
    int speed{};
    uint32_t step{}; // Animation steps since the battle began.
    int range{};
    int bank{};
    int marker_time{};
    int local_direction{};
    bool turn_pending{};
    bool local_undo{};
    bool cell_order{};
    bool fields{};
    Position area_focus{};
    bool finishing_step{};
    Timer phaseTimer;
    Timer animation;
    Timer music;
    BattlePhase phase;
    std::array<CloseCombatScore, 2> duel{};
    std::array<int, 2> combatant{};
    std::array<int, 2> pose_time{};
    std::array<Projectile, game_limits::projectileSlots> shots{};
    std::array<Projectile, game_limits::projectileSlots> trails{};
    std::array<Pulse, game_limits::maxUnits> pulses{};
    std::array<Push, game_limits::maxUnits> pushes{};
    int pulse_count{};
    int push_count{};
    bool effect_busy{};
    uint32_t last_effect{};
    int shot_count{};
    int volley_start{};
    int trail_count{};
    bool reacting{};
    bool no_selection{};
    std::optional<int> outgoing; // The army that moved last, unless the battle was just loaded.
    bool skippedOpponents{};     // The turn came straight back to the same army.
    std::array<Fallen, game_limits::maxFallen> fallen{};
    std::array<uint16_t, game_limits::maxFallen> loss_order{};
    int fallen_count{};
    int recorded_count{};
    std::array<Blast, game_limits::blastSlots> blasts{};
    int blast_count{};
    int lastUnitIndex{};
    int last_movement{};
    int last_uses{};
    bool route_preview{};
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
