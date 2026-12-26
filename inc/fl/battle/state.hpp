#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/combat_rules.hpp" // IWYU pragma: export
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace game_limits
{

inline constexpr size_t blastSlots = 32;
inline constexpr size_t cloudSlots = 256;
inline constexpr size_t projectileSlots = 32;
inline constexpr size_t smokeSlots = 64;
inline constexpr size_t maxFallen = maxUnits * squadMembers;

} // namespace game_limits

namespace field_action
{

inline constexpr int idle = 0;
inline constexpr int moving = idle + 1;
inline constexpr int waitUnit = moving + 1;
inline constexpr int turnEffects = waitUnit + 1;
inline constexpr int followContact = turnEffects + 1;
inline constexpr int turnToContact = followContact + 1;
inline constexpr int fighting = turnToContact + 1;
inline constexpr int pause = fighting + 1;
inline constexpr int crashing = pause + 1;
inline constexpr int focusCell = 9;
inline constexpr int complete = focusCell + 1;
inline constexpr int withdraw = complete + 1;
inline constexpr int handover = withdraw + 1;
inline constexpr int barrage = handover + 1;
inline constexpr int firstBank = 15;

} // namespace field_action

struct Battle
{
    int review_movement{};
    int review_uses{};
    int review_losses{};
    int speed{};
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
    Timer phase;
    Timer animation;
    Timer music;
    int pending{};
    std::array<CloseCombatScore, 2> duel{};
    std::array<int, 2> combatant{};
    std::array<int, 2> pose_time{};
    storage::Buffer<uint8_t> scores;
    storage::Buffer<uint8_t> influence;
    int pressure{};
    std::array<Projectile, game_limits::projectileSlots> shots{};
    std::array<Projectile, game_limits::projectileSlots> trails{};
    std::array<Pulse, game_limits::maxUnits> pulses{};
    std::array<Push, game_limits::maxUnits> pushes{};
    int pulse_count{};
    int push_count{};
    bool effect_busy{};
    bool withdraw_after_effects{};
    uint32_t last_effect{};
    int shot_count{};
    int volley_start{};
    int trail_count{};
    int delay{};
    bool reacting{};
    bool no_selection{};
    std::optional<int> outgoing; // The army that moved last, unless the battle was just loaded.
    bool skippedOpponents{};     // The turn came straight back to the same army.
    std::array<Fallen, game_limits::maxFallen> fallen{};
    std::array<uint16_t, game_limits::maxFallen> loss_order{};
    int fallen_count{};
    int recorded_count{};
    std::vector<ShieldFlash> shields;
    std::array<Cloud, game_limits::cloudSlots> clouds{};
    int cloud_count{};
    std::vector<HullSmoke> leaks;
    int burning{};
    std::vector<VortexBurst> vortexBursts;
    std::array<Blast, game_limits::blastSlots> blasts{};
    int blast_count{};
    std::array<Blast, game_limits::projectileSlots> secondary{};
    int secondary_count{};
    std::array<Smoke, game_limits::smokeSlots> smoke{};
    int smoke_count{};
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
    RouteHeap heap{};
    const Unit * approached{};
};
