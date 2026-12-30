#pragma once

#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/io/record_size.hpp"
#include "fl/render/sprites.hpp"
#include "fl/surface.hpp"
#include "fl/ui/button.hpp"
#include "fl/ui/controls.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>
#include <vector>

namespace game_limits
{

inline constexpr size_t collapseStages = 7;
inline constexpr size_t effectFrames = 5;
inline constexpr size_t objectiveFrames = 20;
inline constexpr size_t movingBarrageFrames = 24;
inline constexpr size_t movingBarrageSheets = 6;
inline constexpr size_t wreckFrames = 6;
inline constexpr size_t coverageLookahead = 10;
inline constexpr size_t orderBytes = 256;
inline constexpr size_t panelButtons = 26;
inline constexpr size_t turnAnnouncementFormatBytes = 80;
inline constexpr size_t speedLevels = 5;
inline constexpr size_t fieldWidth = canvas::width;
inline constexpr size_t fieldHeight = viewport::height;

} // namespace game_limits

struct BattleView
{
    uint32_t animationTime{};
    Bitmap background;
    Bitmap ork_background;
    Bitmap badges;
    std::array<Button, game_limits::panelButtons> buttons;
    std::array<Button, game_limits::panelButtons> ork_buttons;
    std::array<Rect, game_limits::speedLevels> speeds{};
    int speed_button{};
    int displayedHover{};
    int displayedPassengerCount{};
    OptionsScreen optionsScreen;
    std::array<Button, 2> arrows;
    std::array<char, game_limits::orderBytes> order_error{};
    bool autosaveDue{}; // Written once no action is running any more.
    bool autosaveFailed{};
    bool autosaveFailureShown{};
    bool errorKeepsHint{};
    bool leaveAfterError{};
    bool skipHover{};
    std::array<char, game_limits::messageBytes> end_question{};
    std::array<char, game_limits::messageBytes> detachmentDoneQuestion{};
    std::array<char, game_limits::messageBytes> kustomForceFieldPrompt{};
    std::array<char, game_limits::turnAnnouncementFormatBytes> turnAnnouncementFormat{};
    bool shifted{};
    bool embarking{};
    bool board_clicked{};
    bool picked{};
    int pick_x{};
    int pick_y{};
    int pickedColumn{};
    int pickedRow{};
    int target_x{};
    int target_y{};
    int backing_left{};
    int backing_top{};
    int backing_zoom{};
    bool backing_grid{};
    std::array<std::array<uint16_t, game_limits::fieldWidth>, game_limits::fieldHeight> map_pixels{};
    Rect exposed{};
    bool paintingImpact{};
    std::vector<CoveredTerrain> coveredTerrain;
    bool collecting_runs{};
    std::array<std::array<uint8_t, (2 * game_limits::fieldWidth) + game_limits::coverageLookahead>, game_limits::fieldHeight>
        run_coverage{};
    std::array<std::array<uint8_t, game_limits::fieldWidth>, game_limits::fieldHeight> odd_starts{};
    std::array<std::list<UnitArt>, game_limits::armySlots> art;
    int music_delay{};
    std::array<int, game_limits::armySlots> displayedMoraleScore{};
    int marker_dx{};
    int marker_dy{};
    int marker_dz{};
    Position charge_origin{};
    int panelFacing{};
    int key_hover{};
    bool combat_hover{};
    std::array<int, game_limits::squadMembers> pre_pan_frame{};
    int pre_pan_left{};
    int pre_pan_top{};
    int passengerPanelUnit{};
    std::array<int, map_limits::objectiveSlots> objective_frame{};
    std::array<int, map_limits::objectiveSlots> objective_delay{};
    int deflectorShieldFrame{};
    int deflectorShieldDelay{};
    int target_frame{};
    int target_delay{};
    int target_cycles{};
    bool zoom_changed{};
    bool projected_spans{};
    bool terrain_dirty{};
    bool redraw_due{};
    bool repaint{};
    bool refresh_hint{};
    bool hide_hint{};
    bool await_hover{};
    bool rejectedOrderHint{};
    std::list<AreaAnimation> areas;
    std::array<std::array<Pose, game_limits::objectiveFrames>, 3> objective{};
    std::array<Pose, 2> deflectorShield{};
    std::array<Pose, game_limits::effectFrames> target_marker{};
    std::array<std::array<Pose, game_limits::movingBarrageFrames>, game_limits::movingBarrageSheets> moving_barrage_art{};
    std::array<std::array<Pose, game_limits::movingBarrageFrames>, 3> vortexArt{};
    std::array<std::array<Pose, game_limits::movingBarrageFrames>, 2> sparkArt{};
    std::array<std::array<Pose, game_limits::collapseStages>, 3> emberArt{};
    BattleEffects effects;
    std::array<Pose, game_limits::effectFrames> flash{};
    std::array<std::array<Pose, ShieldFlash::frames>, 3> shieldArt{};
    std::array<Pose, game_limits::effectFrames> explosion{};
    std::array<Pose, game_limits::wreckFrames> wreck_smoke{};
    std::array<std::array<Pose, game_limits::collapseStages>, game_limits::collapseStages> collapse{};
    std::array<Pose, game_limits::effectFrames> hull_smoke{};
    std::array<std::array<Pose, 2>, 2> lift_beam{};
    std::array<std::array<std::array<Pose, missile_art::missileFrames>, record_size::directions>, missile_art::missileSheets>
        missiles{};
};
