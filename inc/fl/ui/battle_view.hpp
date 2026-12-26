#pragma once

#include "fl/battle/limits.hpp"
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

inline constexpr size_t coverageLookahead = 10;
inline constexpr size_t orderBytes = 256;
inline constexpr size_t panelButtons = 26;
inline constexpr size_t playerFormatBytes = 80;
inline constexpr size_t speedLevels = 5;
inline constexpr size_t fieldWidth = canvas::width;
inline constexpr size_t fieldHeight = viewport::height;

} // namespace game_limits

struct BattleView
{
    Bitmap background;
    Bitmap ork_background;
    Bitmap badges;
    std::array<Button, game_limits::panelButtons> buttons;
    std::array<Button, game_limits::panelButtons> ork_buttons;
    std::array<Rect, game_limits::speedLevels> speeds{};
    int speed_button{};
    int displayedHover{};
    int displayedPassengerCount{};
    Settings settings;
    std::array<Button, 2> arrows;
    std::array<char, game_limits::orderBytes> order_error{};
    std::array<char, game_limits::messageBytes> end_question{};
    std::array<char, game_limits::messageBytes> spent_question{};
    std::array<char, game_limits::messageBytes> field_question{};
    std::array<char, game_limits::playerFormatBytes> player_format{};
    bool shifted{};
    bool boarding{};
    bool board_clicked{};
    bool picked{};
    int pick_x{};
    int pick_y{};
    int pick_col{};
    int pick_row{};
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
};
