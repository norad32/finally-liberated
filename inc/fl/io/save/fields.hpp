#pragma once

#include "fl/battle/phase.hpp"
#include "fl/io/asset.hpp"

struct Battle;
struct Game;
struct Reader;

namespace combat_effects
{

[[nodiscard]] Asset saveFields(const Battle & battle);
[[nodiscard]] bool loadFields(Game * game, Reader * reader, Phase phase);

} // namespace combat_effects
