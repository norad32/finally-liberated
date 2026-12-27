#pragma once

#include "fl/battle/map.hpp"
#include "fl/render/sprites.hpp"
#include "fl/ui/battle_view.hpp"

namespace sprite_art
{

inline constexpr int driveFrames = 8;
inline constexpr int effectFrames = 5;

const AreaAnimation * animationFor(const BattleView & view, const Area & area);

} // namespace sprite_art
