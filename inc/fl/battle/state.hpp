#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/combat_rules.hpp" // IWYU pragma: export
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/io/record_size.hpp"
#include "fl/render/sprites.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/ui/button.hpp"
#include "fl/ui/controls.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <optional>
#include <vector>

namespace game_limits
{

inline constexpr size_t blastTypes = 6;
inline constexpr size_t cloudSlots = 256;
inline constexpr size_t collapseStages = 7;
inline constexpr size_t effectFrames = 5;
inline constexpr size_t fieldHeight = viewport::height;
inline constexpr size_t fieldWidth = canvas::width;
inline constexpr size_t coverageLookahead = 10;
inline constexpr size_t objectiveFrames = 20;
inline constexpr size_t orderBytes = 256;
inline constexpr size_t panelButtons = 26;
inline constexpr size_t playerFormatBytes = 80;
inline constexpr size_t projectileSlots = 32;
inline constexpr size_t pulseFrames = 24;
inline constexpr size_t pulseSheets = 6;
inline constexpr size_t smokeSlots = 64;
inline constexpr size_t speedLevels = 5;
inline constexpr size_t wreckFrames = 6;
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
    Bitmap background;
    Bitmap ork_background;
    Bitmap badges;
    Settings settings;
    std::array<Button, game_limits::panelButtons> buttons;
    std::array<Button, game_limits::panelButtons> ork_buttons;
    std::array<Button, 2> arrows;
    std::array<int, game_limits::armySlots> displayed_score{};
    int review_movement{};
    int review_uses{};
    int review_losses{};
    std::array<Rect, game_limits::speedLevels> speeds{};
    int speed{};
    int speed_button{};
    int range{};
    int bank{};
    int marker_time{};
    int marker_dx{};
    int marker_dy{};
    int marker_dz{};
    Position charge_origin{};
    int panel_direction{};
    int displayedHover{};
    int key_hover{};
    int local_direction{};
    bool combat_hover{};
    bool turn_pending{};
    bool local_undo{};
    bool boarding{};
    bool markAllStructures{};
    bool board_clicked{};
    std::array<int, game_limits::squadMembers> pre_pan_frame{};
    bool cell_order{};
    bool shifted{};
    bool fields{};
    Position area_focus{};
    int passengerPanelUnit{};
    int displayedPassengerCount{};
    Rect exposed{};
    std::array<char, game_limits::orderBytes> order_error{};
    std::array<int, map_limits::objectiveSlots> objective_frame{};
    std::array<int, map_limits::objectiveSlots> objective_delay{};
    std::list<AreaAnimation> areas;
    std::array<std::array<Pose, game_limits::objectiveFrames>, 3> objective{};
    std::array<Pose, 2> field{};
    int field_frame{};
    int field_delay{};
    std::array<Pose, game_limits::effectFrames> target_marker{};
    int target_x{};
    int target_y{};
    int target_frame{};
    int target_delay{};
    int target_cycles{};
    int backing_left{};
    int backing_top{};
    int backing_zoom{};
    bool backing_grid{};
    bool zoom_changed{};
    bool projected_spans{};
    bool terrain_dirty{};
    bool map_stale{};
    bool redraw_due{};
    bool paintingImpact{};
    std::vector<CoveredTerrain> coveredTerrain;
    std::array<std::array<uint8_t, (2 * game_limits::fieldWidth) + game_limits::coverageLookahead>, game_limits::fieldHeight>
        run_coverage{};
    std::array<std::array<uint8_t, game_limits::fieldWidth>, game_limits::fieldHeight> odd_starts{};
    bool collecting_runs{};
    int pick_x{};
    int pick_y{};
    int pick_col{};
    int pick_row{};
    bool picked{};
    bool repaint{};
    bool refresh_hint{};
    bool hide_hint{};
    bool await_hover{};
    bool rejectedOrderHint{};
    bool finishing_step{};
    std::array<std::array<uint16_t, game_limits::fieldWidth>, game_limits::fieldHeight> map_pixels{};
    std::array<std::list<UnitArt>, game_limits::armySlots> art;
    Timer phase;
    Timer animation;
    Timer music;
    int music_delay{};
    int pending{};
    std::array<CloseCombatScore, 2> duel{};
    std::array<int, 2> combatant{};
    std::array<int, 2> pose_time{};
    std::array<char, game_limits::messageBytes> end_question{};
    std::array<char, game_limits::messageBytes> spent_question{};
    std::array<char, game_limits::messageBytes> field_question{};
    std::array<char, game_limits::playerFormatBytes> player_format{};
    storage::Buffer<uint8_t> scores;
    storage::Buffer<uint8_t> influence;
    int pressure{};
    std::array<Projectile, game_limits::projectileSlots> shots{};
    std::array<Projectile, game_limits::projectileSlots> trails{};
    std::array<std::array<Pose, game_limits::pulseFrames>, game_limits::pulseSheets> pulse_art{};
    std::array<std::array<Pose, game_limits::pulseFrames>, 3> vortexArt{};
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
    std::array<Pose, game_limits::effectFrames> flash{};
    std::array<std::array<Pose, ShieldFlash::frames>, 3> shieldArt{};
    std::vector<ShieldFlash> shields;
    std::array<Pose, game_limits::effectFrames> explosion{};
    std::array<Pose, game_limits::wreckFrames> wreck_smoke{};
    std::array<std::array<Pose, game_limits::collapseStages>, game_limits::collapseStages> collapse{};
    std::array<Cloud, game_limits::cloudSlots> clouds{};
    int cloud_count{};
    std::array<Pose, game_limits::effectFrames> hull_smoke{};
    std::array<std::array<Pose, 2>, 2> lift_beam{};
    std::vector<HullSmoke> leaks;
    int burning{};
    std::vector<VortexBurst> vortexBursts;
    std::array<Blast, game_limits::blastTypes> blasts{};
    int blast_count{};
    std::array<Blast, game_limits::projectileSlots> secondary{};
    int secondary_count{};
    std::array<std::array<std::array<Pose, missile_art::missileFrames>, record_size::directions>, missile_art::missileSheets>
        missiles{};
    std::array<Smoke, game_limits::smokeSlots> smoke{};
    int smoke_count{};
    std::array<int, missile_art::missileSheets> missile_key{};
    std::array<std::array<int, record_size::directions>, missile_art::missileSheets> missile_length{};
    int lastUnitIndex{};
    int last_movement{};
    int last_uses{};
    bool route_preview{};
    Unit * sortie{};
    int priorSelection{-1};
    bool strikeUsed{};

    // The last target the computer rated for a later weapon, as a one-based unit ID. Only saves use it.
    uint32_t laterTarget{};
    bool thinking{};
    RouteHeap heap{};
    const Unit * approached{};
};
