#pragma once

#include "fl/battle.hpp"
#include "fl/render/sprites.hpp"

namespace sprite_art
{

inline constexpr int driveFrames = 8;
inline constexpr int effectFrames = 5;
inline constexpr int fieldUnit = 3120;

const AreaAnimation * animationFor(const Battle & battle, const Area & area);

} // namespace sprite_art
