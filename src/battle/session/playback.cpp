#include "fl/battle/playback.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/game.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>

std::optional<size_t> playBack(Game & game, std::span<const RecordedOrder> log)
{
    const auto & battle = game.session.battle;

    size_t i = 0;

    for (const RecordedOrder & entry : log)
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

        game.random.state = entry.random;
        std::ignore = submit(game, entry.order);

        if (stateHash(game.session, game.random) != entry.hash)
        {
            return i;
        }

        i++;
    }

    return std::nullopt;
}
