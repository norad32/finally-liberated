#include "fl/audio/battle_sound.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <variant>

namespace battle_sound
{

namespace
{

template <typename Silent>
void play(Game & /*game*/, const Silent & /*event*/)
{
}

void play(Game & game, const battle_event::MotionStarted & event)
{
    motionSound(&game, &game.session.units.at(event.unitIndex));
}

void play(Game & game, const battle_event::MotionStopped & event)
{
    stopMotionSound(&game, &game.session.units.at(event.unitIndex));
}

void play(Game & game, const battle_event::ShotFired & event)
{
    weaponSound(&game, event.weapon, false);
}

void play(Game & game, const battle_event::CloseCombatHit & event)
{
    closeCombatSound(&game, event.weapon);
}

void play(Game & game, const battle_event::TowerDischarged & /*event*/)
{
    towerSound(game);
}

void play(Game & game, const battle_event::ShieldHit & /*event*/)
{
    impactSound(&game, true);
}

void play(Game & game, const battle_event::ArmourHit & /*event*/)
{
    impactSound(&game, false);
}

void play(Game & game, const battle_event::BlastLanded & event)
{
    areaSound(&game, event.weapon);
}

void play(Game & game, const battle_event::SquadMemberLost & event)
{
    lossSound(&game, &game.session.units.at(event.unitIndex));
}

void play(Game & game, const battle_event::UnitCrashed & /*event*/)
{
    crashSound(game);
}

// The original picks a sample here but never plays it.
void play(Game & game, const battle_event::OccupantsCrushed & /*event*/)
{
    const CosmeticRandom random{game.random};
    random.draw("collapse:1");
    random.draw("dispatch_sample:1");
}

} // namespace

void confirm(Game & game)
{
    clickSound(&game);
}

void selectForDeployment(Game & game, const Unit & unit)
{
    selectionSound(&game, &unit, false);
}

void selectForBattle(Game & game, const Unit & unit)
{
    selectionSound(&game, &unit, true);
}

void raiseMotion(Game & game, const Unit & unit)
{
    raiseMotionSound(&game, &unit);
}

void listen(Game & game)
{
    game.events.add([&game](const Event & event)
                    { std::visit([&game](const auto & occurred) { play(game, occurred); }, event); });
}

void advancePlaylist(Game & game, int32_t elapsed)
{
    constexpr uint32_t secondMs = 1000;
    pollPlaylist(&game, static_cast<int>((static_cast<uint32_t>(elapsed) + (secondMs / 2)) / secondMs));
}

} // namespace battle_sound
