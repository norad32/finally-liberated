#include "battle/sound.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include <cstdint>

namespace battle_sound
{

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

void startMotion(Game & game, Unit & unit)
{
    motionSound(&game, &unit);
}

void raiseMotion(Game & game, Unit & unit)
{
    raiseMotionSound(&game, &unit);
}

void stopMotion(Game & game, Unit & unit)
{
    stopMotionSound(&game, &unit);
}

void fire(Game & game, const Weapon * weapon)
{
    weaponSound(&game, weapon, false);
}

void hitShield(Game & game)
{
    impactSound(&game, true);
}

void hitArmour(Game & game)
{
    impactSound(&game, false);
}

void blast(Game & game, const Weapon * weapon)
{
    areaSound(&game, weapon);
}

void casualty(Game & game, const Unit & unit)
{
    lossSound(&game, &unit);
}

void crash(Game & game)
{
    combat_effects::crashSound(game);
}

void advancePlaylist(Game & game, int32_t elapsed)
{
    constexpr uint32_t secondMs = 1000;
    pollPlaylist(&game, static_cast<int>((static_cast<uint32_t>(elapsed) + (secondMs / 2)) / secondMs));
}

} // namespace battle_sound
