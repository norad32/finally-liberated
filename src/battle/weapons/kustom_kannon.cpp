#include "battle/combat/casualties.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/map/structures.hpp"
#include "battle/movement/travel_cost.hpp"
#include "battle/weapons/effects.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/structures.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int hitSpacingMs = 200;

void misfire(BattleGame & game, Unit & gun, const Weapon * weapon)
{
    if ((gun.flags & unit_flag::titan) != 0U)
    {
        return;
    }

    // The armour rolls count, but never save the gun.
    combat::Point point = combat::tilePoint(game.session.map, gun.position);
    static_cast<void>(combat::impact(game, &gun, &gun, weapon, point));
    combat::casualty(game, &gun, "special_attack:1");
}

void kickBack(MatchState & session, Unit & gun, int facing)
{
    const int back = board::opposite(facing);
    const Position dest = board::adjacent(gun.position, back);

    if ((mapCell(&session.map, dest.x, dest.y) != nullptr) && canLand(&session, &gun, dest.x, dest.y, back))
    {
        refreshStructures(&session, gun.position, dest);
        gun.position = gun.route.goal = dest;
        gun.reserved = gun.stripped = false;
    }
}

} // namespace

/* Kustom guns roll once for the volley. Each round aims at the marker again, but only a
   successful accuracy roll replaces the previous impact result. Each penetration gets its
   own callback. */
void weapon_effects::fireKustom(BattleGame & game, Unit * left, Unit * target, const Weapon * weapon)
{
    MatchState & session = game.session;
    Battle & battle = *session.battle;
    const int count = 1 + (Dice{game.rng}.roll("special_attack:1") % 10);

    if (count == 1)
    {
        misfire(game, *left, weapon);
        return;
    }

    const int facing = board::heading(left->position.facing);
    const auto & mount = left->unitType->offsets.front();
    const combat::Point offset = combat::project(facing, {.x = mount.at(0), .y = mount.at(1)});
    const combat::Point origin = combat::tilePoint(session.map, left->position);
    combat::ImpactResult result = combat::ImpactResult::None;

    for (int i = 0; i < count; i++)
    {
        combat::Point aim = combat::tilePoint(session.map, target->position);

        if (Dice{game.rng}.roll("special_attack:9") % board::percent <= hitChance(&session, left, target, 0))
        {
            result = combat::impact(game, left, target, weapon, aim);
        }

        if (result == combat::ImpactResult::None)
        {
            aim = combat::extendRay(session.map, origin, aim);
        }

        Projectile & shot = battle.shots.at(battle.shot_count++);
        shot = Projectile{
            .weapon = weapon,
            .source = session.unitIndex(left),
            .target = session.unitIndex(target),
            .cell = target->position,
            .x = origin.x + offset.x,
            .y = origin.y + offset.y - mount.at(2),
            .delay = (result != combat::ImpactResult::None) ? hitSpacingMs * i : 1,
            .height = mount.at(2),
        };
        shot.land(result);
        flight::fly(*session.battle, &shot, facing, aim.x, aim.y, combat::longestSide({.x = shot.x, .y = shot.y}, aim));
    }

    // The shots start above the old cell even after a freestanding gun kicks back.
    if ((left->flags & unit_flag::titan) == 0U)
    {
        kickBack(session, *left, facing);
    }
}
