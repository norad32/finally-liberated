#include "fl/battle/playback.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/game.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>

std::optional<size_t> playBack(Game & game, std::span<const RecordedCommand> log)
{
    const auto & battle = game.session.battle;

    size_t i = 0;

    for (const RecordedCommand & entry : log)
    {
        while (battle && (battle->step < entry.step))
        {
            const uint32_t step = battle->step;
            pollGame(&game, battle->animation.start() + static_cast<uint32_t>(battle->animation.period()));

            if (battle && (battle->step == step))
            {
                return i;
            }
        }

        game.rng.state = entry.random;
        std::ignore = submit(game, entry.command);

        if (stateHash(game.session, game.rng) != entry.hash)
        {
            return i;
        }

        i++;
    }

    return std::nullopt;
}
