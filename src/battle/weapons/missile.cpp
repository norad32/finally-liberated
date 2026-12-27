#include "battle/weapons/missile.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/launch.hpp"
#include "battle/weapons/volley.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int vortexDelayMs = 80;

} // namespace

void missile::launch(BattleGame & game, const Unit & unit, Projectile & shot)
{
    auto & session = game.session;
    auto & battle = *session.battle;
    const bool vortex = shot.missile == Missile::Vortex;
    const auto from = unit.position;

    const auto end = shot.cell;
    const int angle = tileDirection(from.x, from.y, end.x, end.y, 0);
    const int slot = (vortex || unit.isTitan()) ? 2 : 0;
    const combat::Point offset = volley::mountOffset(unit, slot, angle);
    const combat::Point origin = combat::tilePoint(session.map, from);
    shot.height = binary::signExtend(unit.unitType->offsets.at(slot).at(2));
    shot.endHeight = vortex ? board::elevationStep : shot.height + combat_rules::missileRise;
    shot.x = origin.x + offset.x;
    shot.y = origin.y + offset.y;
    shot.delay = vortex ? vortexDelayMs : 1;
    const combat::Point muzzle{.x = shot.x, .y = shot.y};
    combat::Point aim = combat::tilePoint(session.map, end);
    aim.x += static_cast<int>(vortex && (from.x == end.x));
    const int span = combat::longestSide(muzzle, aim);

    if (shot.clipped)
    {
        aim = combat::extendRay(session.map, muzzle, aim);
    }

    const BattlePhase before = battle.phase;
    flight::fly(*session.battle, &shot, angle, aim.x, aim.y, span);
    battle.area_focus = end;
    battle.phase.followToTile();

    if (vortex && (span <= combat_rules::shortSpan))
    {
        battle.phase.resume(before);
    }
}

int missile::rollPayload(Dice dice)
{
    return 3 + (dice.roll("launch_special:2") % 4);
}
