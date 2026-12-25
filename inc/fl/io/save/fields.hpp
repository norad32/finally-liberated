#pragma once

#include "fl/io/asset.hpp"

struct Battle;
struct Game;
struct Reader;

namespace combat_effects
{

[[nodiscard]] Asset saveFields(const Battle & battle);
[[nodiscard]] bool loadFields(Game * game, Reader * reader, unsigned pending);

} // namespace combat_effects
