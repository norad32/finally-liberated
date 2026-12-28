#include "fl/battle_view/camera.hpp"
#include "battle_view/view.hpp"
#include "fl/battle/event.hpp"
#include "fl/game.hpp"
#include "fl/render/sprites.hpp"
#include "fl/ui/battle_view.hpp"
#include <variant>

namespace
{

template <typename Unseen>
void watch(const Game & /*game*/, const Unseen & /*event*/)
{
}

void watch(Game & game, const battle_event::UnitActed & event)
{
    battle_view::follow(&game,
                        &game.session.units.at(event.unitIndex),
                        event.atTarget ? battle_view::Framing::IncludeTarget : battle_view::Framing::UnitOnly);
}

void watch(Game & game, const battle_event::LocationActed & event)
{
    battle_view::centre(&game.session, event.location);
}

void watch(Game & game, const battle_event::ImpactAwaited & event)
{
    battle_view::focus(&game, event.tile);
}

void watch(Game & game, const battle_event::CraterChanged & event)
{
    paintCrater(&game, event.structureIndex);
}

void watch(const Game & game, const battle_event::TerrainChanged & /*event*/)
{
    game.session.battleView->terrain_dirty = true;
}

} // namespace

void battle_camera::listen(Game & game)
{
    game.events.add([&game](const Event & event)
                    { std::visit([&game](const auto & occurred) { watch(game, occurred); }, event); });
}
