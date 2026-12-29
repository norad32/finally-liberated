#pragma once

#include "fl/battle/limits.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regiments.hpp" // IWYU pragma: export
#include "fl/core/input.hpp"
#include "fl/io/asset.hpp"
#include "fl/surface.hpp"
#include "fl/ui/button.hpp"
#include "fl/ui/controls.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

struct Game;
struct Session;

namespace game_limits
{

inline constexpr size_t strategicMapControls = 9;
inline constexpr size_t strategicMapRows = 348;
inline constexpr size_t friendlyBytes = 48;

} // namespace game_limits

struct MaskRun
{
    int start;
    int end;
    int next;
};

struct StrategicMap
{
    Bitmap background;
    Bitmap base;
    storage::Buffer<MaskRun> runs;
    int run_count;
    std::array<int, map_limits::regionCount> first;
    storage::Buffer<uint16_t> work;
    std::array<std::array<uint16_t, canvas::width>, game_limits::strategicMapRows> scaled;
    storage::Buffer<uint8_t> mask;
    Asset strings;
    std::array<Button, game_limits::strategicMapControls> controls;
    std::array<Button, 2> arrows;
    std::array<uint8_t, map_limits::detachmentSlots> marker_order;
    int attack_target;
    int width;
    int height;
    int x;
    int y;
    int actions;
    int hover;
    int focus;
    int previousResourcePoints;
    bool tint;
    bool briefing;
    bool clear_hint;
    bool renewed;
    bool back_enabled;
    std::array<char, game_limits::messageBytes> heading;
    std::array<char, game_limits::friendlyBytes> friendly;
    Asset article;
    std::array<std::array<char, game_limits::labelBytes>, 2> status;
    std::array<char, game_limits::messageBytes> leave;
    std::array<char, game_limits::messageBytes> campaignTurnPrompt;
};

int regionHop(const Session * session, int origin, int goal);
bool openStrategicMap(Game * game, bool reinforce);
void resumeStrategicMap(Game * game);
void selectCampaignRegiment(Session * session, int index);
void moveCard(Session * session, int destination, int source);
void finishCampaignRegiment(Session * session);
bool settleRegion(Game * game);
bool resumeDefence(Game * game);
void requestedScenes(Game * game, bool all);
void drawStrategicMap(Game * game);
void handleStrategicMapInput(Game * game, Input input);
