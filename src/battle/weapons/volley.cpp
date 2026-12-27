#include "battle/weapons/volley.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/force_field.hpp"
#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/io/reader.hpp"

combat::Point volley::mountOffset(const Unit & unit, int slot, int direction)
{
    const auto & mount = unit.unitType->offsets.at(slot);
    const combat::Point offset = combat::project(direction, {.x = mount.front(), .y = mount.at(1)});
    return {.x = offset.x, .y = offset.y - mount.at(2)};
}

int volley::shotCount(const Unit & unit, int slot)
{
    return unit.isTitan() ? unit.quantity.at(slot) : unit.unitType->first.at(slot);
}

void volley::project(const MatchState & session, const Unit & left, int slot, Projectile & shot, combat::Point aim)
{
    /* Fire from the displayed anchor. Unlike the impact marker, a plane above a flat tile set
       has no slope bias. */
    const bool aircraft = left.isAircraft();
    combat::Point anchor{
        .x = left.position.x * board::tilePixels,
        .y = (aircraft ? groundY(&session.map, left.position) : screenY(&session.map, left.position)) - left.altitude,
    };

    if (left.isSquad())
    {
        int dx{};
        int dy{};
        memberOffset(left, session.viewOf(left), board::leader, &dx, &dy);
        anchor.x += dx;
        anchor.y += dy;
    }

    const combat::Point offset = mountOffset(left, slot, board::heading(left.position.facing));
    const combat::Point muzzle{.x = anchor.x + offset.x, .y = anchor.y + offset.y};
    const int angle = board::shotDirection(aim.x - anchor.x, aim.y - anchor.y);
    const int span = combat::longestSide(muzzle, aim);
    shot.x = muzzle.x;
    shot.y = muzzle.y;
    shot.height = binary::signExtend(left.unitType->offsets.at(slot).at(2));

    if ((shot.result == combat::ImpactResult::None) && (shot.area == 0) &&
        ((shot.weapon->flags & weapon_flag::minimumRange) == 0U))
    {
        aim = combat::extendRay(session.map, muzzle, aim);
    }

    flight::fly(*session.battle, &shot, angle, aim.x, aim.y, span);

    if (shot.redirected)
    {
        shot.target = combat::fieldSource(&session, shot.cell, left.target);
    }
}
