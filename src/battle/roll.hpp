#pragma once

#include "fl/game.hpp"
#include "fl/runtime.hpp"

namespace combat
{

[[nodiscard]] inline int roll(Game & game, const char * site)
{
    return battleDrawAt(&game.rng, site);
}

} // namespace combat
