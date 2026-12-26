#include "io/save/unit_header.hpp"
#include "fl/battle.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/aircraft_pose.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

static_assert(game_limits::routeSegments == slot_rules::routeRuns);

bool restoreReplacement(const Catalog & catalog, Unit & unit, uint32_t key)
{
    if (unit.unitType->key != unit_key::deathstrike)
    {
        return key == 0U;
    }

    return (key <= INT16_MAX) && mountWeapon(&catalog, &unit, 1, static_cast<int>(key));
}

bool validLocation(const Session & session, const Unit & unit, int unitSlot, bool parked)
{
    constexpr unsigned parkedMask = unit_flag::destroyed | unit_flag::inTransit;
    const UnitType & type = *unit.unitType;
    const auto & strip = battleRegion(&session)->enemy.strips.at(unit.detachment);
    const bool unused = (unit.side != session.owner) && (session.force_count != 0) && (session.round == 1) && (unitSlot > 0) &&
                        (strip.at(unitSlot).x == 0) && (strip.at(unitSlot).y == -2) && (strip.at(unitSlot).facing == 0);
    const Position & position = unit.position;
    const Position & goal = unit.route.goal;

    // Both parked aircraft and unused positions in a regional strip may start off-map.
    if ((position.y < 0) && (!(parked || unused) || (position.x != 0) || (position.y != -2) || (goal.x != 0) || (goal.y != -2)))
    {
        return false;
    }

    const int movementLimit = (type.speed * 2) + (((type.flags & unit_type_flag::variableSpeed) != 0U) ? board::dieSides : 0);

    return (mapCell(&session.map, goal.x, goal.y) != nullptr) && (mapCell(&session.map, position.x, position.y) != nullptr) &&
           ((unit.flags & parkedMask) == (parked ? unit_flag::destroyed : 0U)) && (unit.movement <= movementLimit);
}

bool validRoute(const MatchState & match, const Unit & unit, const UnitHeader & header, int mode)
{
    const int heading = board::heading(unit.position.facing);

    if ((unit.route.count != 0) && !hasRetainedLeg(match, unit))
    {
        return false;
    }

    if (header.turning &&
        ((header.frame >= board::directions) || std::cmp_not_equal(unit.route.runs.front().direction, heading)))
    {
        return false;
    }

    if (mode == board::standing(0))
    {
        return true;
    }

    // A failed charge or an order that ends before the first step leaves the mode unchanged.
    const bool squad = squadSize(unit.unitType) > 1;

    if ((unit.route.count == 0) && ((mode == board::charging) || (squad && (mode == board::advancing))))
    {
        return true;
    }

    // A vehicle can finish its last run in advancing mode with an idle pose.
    const bool arrived = (match.force_count != 0) && (unit.route.goal.x == unit.position.x) &&
                         (unit.route.goal.y == unit.position.y) && (header.frame == heading);
    return (mode == board::advancing) && !squad && (((unit.flags & unit_flag::acted) != 0U) || arrived || header.turning);
}

} // namespace

// Handover can interrupt a turn into the last leg. The vehicle rests on
// reload but keeps the run until another order replaces it.
bool hasRetainedLeg(const MatchState & match, const Unit & unit)
{
    constexpr unsigned invalidRouteFlags = unit_flag::inactive | unit_flag::inTransit | unit_flag::aircraft | unit_flag::squad;
    const Route & route = unit.route;

    if ((match.force_count == 0) || (match.stage == 0U) || (route.count != 1) || ((unit.flags & invalidRouteFlags) != 0U))
    {
        return false;
    }

    const Run run = route.runs.front();

    if ((run.length == 0U) || (run.direction > slot_rules::lastHeading))
    {
        return false;
    }

    int x = unit.position.x;
    int y = unit.position.y;

    for (int i = 0; std::cmp_less(i, run.length); i++)
    {
        y += step_y.at(binary::parity(x)).at(run.direction);
        x += step_x.at(run.direction);

        if (mapCell(&match.map, x, y) == nullptr)
        {
            return false;
        }
    }

    return (x == route.goal.x) && (y == route.goal.y);
}

void writeUnitHeader(Writer & writer, const Unit & unit, int frame)
{
    put16(&writer, unit.position.x);
    put16(&writer, unit.position.y);
    put32(&writer, unit.flags);
    put16(&writer, unit.movement);
    put16(&writer, unit.uses);
    put16(&writer, unit.snapFireShots);
    put16(&writer, unit.position.facing);
    put16(&writer, unit.formation_x);
    put16(&writer, unit.formation_y);
    put16(&writer, unit.route.goal.x);
    put16(&writer, unit.route.goal.y);
    put32(&writer, unit.route.count);

    // All eight pairs are persisted, including unused bytes after arrival.
    for (const Run run : unit.route.runs)
    {
        put8(&writer, run.length);
        put8(&writer, run.direction);
    }

    put32(&writer, unit.replacement != nullptr ? unit.replacement->key : 0);
    put16(&writer, frame);
    put32(&writer, std::to_underlying(unit.id));
    // The position fraction holds prior Close Combat engagements until the next refresh.
    put16(&writer, unit.engagements);
}

std::optional<UnitHeader>
readUnitHeader(Reader & reader, const Session & session, const Catalog & catalog, Unit & unit, int unitSlot)
{
    unit.position.x = binary::signedWord(&reader);
    unit.position.y = binary::signedWord(&reader);
    unit.flags = dword(&reader);
    unit.movement = word(&reader);
    unit.uses = word(&reader);
    unit.snapFireShots = word(&reader);
    unit.position.facing = word(&reader);
    unit.formation_x = binary::signedWord(&reader);
    unit.formation_y = binary::signedWord(&reader);
    unit.route.goal.x = binary::signedWord(&reader);
    unit.route.goal.y = binary::signedWord(&reader);
    const uint32_t runs = dword(&reader);

    if (runs > 1U)
    {
        return std::nullopt;
    }

    unit.route.count = static_cast<int>(runs);

    for (auto & run : unit.route.runs)
    {
        run.length = byte(&reader);
        run.direction = byte(&reader);
    }

    if (!restoreReplacement(catalog, unit, dword(&reader)))
    {
        return std::nullopt;
    }

    const int frame = word(&reader);
    unit.id = UnitId{dword(&reader)};
    unit.engagements = word(&reader);
    const bool parked = isParkedAircraft(session, unit);

    if ((unit.engagements > board::detachmentSlots * board::unitsPerCard) || reader.failed || (unit.id == UnitId{UINT32_MAX}) ||
        !validLocation(session, unit, unitSlot, parked))
    {
        return std::nullopt;
    }

    for (const Unit & previous : std::span{session.units}.first(session.count))
    {
        if (previous.id == unit.id)
        {
            return std::nullopt;
        }
    }

    const int mode = board::withHeading(unit.position.facing, 0);
    const bool turning = (runs != 0U) && (mode == board::advancing);
    const UnitHeader header{.frame = frame, .parked = parked, .turning = turning};

    if (!validRoute(session, unit, header, mode))
    {
        return std::nullopt;
    }

    // The squad had turned its order, but not its figures.
    if ((squadSize(unit.unitType) > 1) && (mode == board::advancing) && (frame < board::directions))
    {
        unit.route.heading = frame;
        unit.route.turning = frame != board::heading(unit.position.facing);
    }

    return header;
}

} // namespace save_io
