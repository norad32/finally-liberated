#pragma once

#include "fl/battle/unit.hpp"
#include "fl/io/asset.hpp"
#include "fl/render/sprites.hpp"
#include <array>
#include <cstddef>
#include <span>

namespace sprite_art
{

inline constexpr int keyModulus = 10000;

bool readLayers(const Game & game, File set, int key, int & layers);
bool defaultPages(Game * game, File archive, Unit * unit, bool restored);
bool unitLayer(Game * game, const Unit * unit, Sprite * layer);

// Flat sheets store several directions consecutively. Nested sheets own
// a separate array per direction; never advance a pointer across rows.
bool actions(Game * game, File archive, int key, unsigned base, unsigned length, std::span<Pose> poses, unsigned frames);

inline constexpr size_t maxActions = 9;
using ActionRows = std::array<std::span<Pose>, maxActions>;
bool readActions(Game * game, File archive, int key, unsigned base, unsigned length, const ActionRows & rows);

template <size_t Frames, size_t Directions>
bool actions(Game * game,
             File archive,
             int key,
             unsigned base,
             unsigned length,
             std::array<std::array<Pose, Frames>, Directions> & poses)
{
    static_assert((Frames > 0) && (Directions <= maxActions));

    if (length > Directions)
    {
        return false;
    }

    ActionRows rows{};

    for (size_t i = 0; i < length; i++)
    {
        rows.at(i) = poses.at(i);
    }

    return readActions(game, archive, key, base, length, rows);
}

} // namespace sprite_art
