#pragma once

#include "fl/battle/phase.hpp"
#include "fl/io/asset.hpp"

struct Battle;
struct Game;
struct Reader;

namespace save_io
{

[[nodiscard]] Asset savePulses(const Battle & battle);
[[nodiscard]] bool loadPulses(Game * game, Reader * reader, Phase phase);

} // namespace save_io
