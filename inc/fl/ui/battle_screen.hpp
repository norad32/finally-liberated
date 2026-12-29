#pragma once

#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/record_size.hpp"
#include "fl/render/sprites.hpp"
#include "fl/surface.hpp"
#include "fl/ui/battle_view.hpp"
#include "fl/ui/button.hpp"
#include "fl/ui/controls.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <list>

namespace game_limits
{

inline constexpr size_t deploymentControls = 18;
inline constexpr size_t warningBytes = 256;

} // namespace game_limits

struct BattleScreen
{
    int edgeTicks{};
    bool cursorOnMap{};
    bool loadingTransport{};
    bool placingObjective{};
    Bitmap briefingBackground;
    Bitmap setup;
    std::array<Bitmap, 2> wallpapers; // Imperial and Ork
    std::array<char, game_limits::messageBytes> caption{};
    int deploymentFocus{}; // Button command, focus on the unit list, or zero for the map.
    int first_row{};
    int facing_dial_front{};
    std::array<Button, game_limits::deploymentControls> controls;
    Asset small_font;
    Asset messages;
    Bitmap scroll;
    Bitmap cursors;
    std::list<Page> pages;
    storage::Buffer<SpritePixel> overlay;
    std::array<bool, game_limits::fieldHeight> active_rows{};
    storage::Buffer<uint16_t> colour;
    storage::Buffer<uint8_t> depth;
    std::list<DeploymentArt> sheets;
    std::array<char, game_limits::messageBytes> leave{};
    std::array<char, game_limits::warningBytes> deploymentAreaWarning{};
    struct
    {
        Button done;
        Bitmap background;
        Bitmap banner;
        std::array<char, game_limits::labelBytes> title{};
        std::array<std::array<char, game_limits::labelBytes>, game_limits::armySlots> players{};
        std::array<char, game_limits::labelBytes> reward_title{};
        std::array<std::array<char, game_limits::labelBytes>, 4> rewardCompanyCommander{};
        Regiment reward{};
        std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels{};
        std::array<int, 4> rows{};
        int count{};
        std::array<int, map_limits::detachmentSlots> lost{};
        std::array<int, map_limits::detachmentSlots> rank{};
        int track{};
        int selected{};
        int first{};
    } casualtyScreen;
};
