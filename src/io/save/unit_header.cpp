#include "io/save/unit_header.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/mounts.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/aircraft_pose.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace save_io
{

namespace
{

static_assert(game_limits::routeSegments == slot_rules::routeRuns);

bool restoreReplacement(LoadLog & log, const Catalog & catalog, Unit & unit, uint32_t key)
{
    if (unit.unitType->key != unit_key::deathstrike)
    {
        return log.expect("replacement weapon", key, 0);
    }

    return ((key <= INT16_MAX) && mountWeapon(&catalog, unit, 1, static_cast<int>(key))) ||
           log.reject(LoadFailure::ContentMissing, "unknown weapon {}", key);
}

bool validLocation(LoadLog & log, const Session & session, const Unit & unit, int unitSlot, bool parked)
{
    const UnitType & type = *unit.unitType;
    const auto & strip = battleRegion(session)->enemy.strips.at(unit.detachment);
    const bool unused = (unit.side != session.viewer) && (session.forceCount != 0) && (session.round == 1) && (unitSlot > 0) &&
                        (strip.at(unitSlot).x == 0) && (strip.at(unitSlot).y == -2) && (strip.at(unitSlot).facing == 0);
    const Position & position = unit.position;
    const Position & goal = unit.route.goal;

    // Both parked aircraft and unused positions in a regional strip may start off-map.
    if ((position.y < 0) && (!(parked || unused) || (position.x != 0) || (position.y != -2) || (goal.x != 0) || (goal.y != -2)))
    {
        return log.reject(LoadFailure::Damaged, "position {}, {}", position.x, position.y);
    }

    const int movementLimit = (type.speed * 2) + (((type.flags & unit_type_flag::variableSpeed) != 0U) ? board::dieSides : 0);

    for (const Position & place : {position, goal})
    {
        if (mapCell(session.map, place.x, place.y) == nullptr)
        {
            return log.reject(LoadFailure::Damaged, "position {}, {}", place.x, place.y);
        }
    }

    if (((unit.flags & unit_flag::destroyed) != 0U) != parked)
    {
        return log.reject(LoadFailure::Damaged, "flags {:#x}", unit.flags);
    }

    return (unit.movement <= movementLimit) ||
           log.reject(LoadFailure::Damaged, "movement {} instead of at most {}", unit.movement, movementLimit);
}

// The vehicle was turning towards its last tile.
bool resumesTurn(const Session & session, const Unit & unit, int frame)
{
    return hasRetainedLeg(session, unit) && (board::withHeading(unit.position.facing, 0) == board::advancing) &&
           (frame < board::directions) &&
           std::cmp_equal(unit.route.runs.front().direction, board::heading(unit.position.facing));
}

// Whether the original also keeps this facing after a move.
bool keepsFacing(const Session & session, const Unit & unit, int frame, bool turning)
{
    const int mode = board::withHeading(unit.position.facing, 0);

    if (mode == board::standing(0))
    {
        return true;
    }

    // A failed charge or an order that ends before the first step leaves the mode unchanged.
    const bool squad = squadSize(*unit.unitType) > 1;

    if ((unit.route.count == 0) && ((mode == board::charging) || (squad && (mode == board::advancing))))
    {
        return true;
    }

    // A vehicle can finish its last run in advancing mode with an idle pose.
    const bool arrived = (session.forceCount != 0) && sameTile(unit.route.goal, unit.position) &&
                         (frame == board::heading(unit.position.facing));
    return (mode == board::advancing) && !squad && (((unit.flags & unit_flag::acted) != 0U) || arrived || turning);
}

} // namespace

// Handover can interrupt a turn into the last leg. The vehicle rests on
// reload but keeps the run until another order replaces it.
bool hasRetainedLeg(const Session & session, const Unit & unit)
{
    constexpr unsigned invalidRouteFlags = unit_flag::inactive | unit_flag::inTransit | unit_flag::aircraft | unit_flag::squad;
    const Route & route = unit.route;

    if ((session.forceCount == 0) || (session.stage == 0U) || (route.count != 1) || ((unit.flags & invalidRouteFlags) != 0U))
    {
        return false;
    }

    const Run run = route.runs.front();

    if ((run.length == 0U) || (run.direction > slot_rules::lastHeading))
    {
        return false;
    }

    Position end = unit.position;

    for (int i = 0; std::cmp_less(i, run.length); i++)
    {
        end = board::adjacent(end, run.direction);

        if (mapCell(session.map, end.x, end.y) == nullptr)
        {
            return false;
        }
    }

    return (end.x == route.goal.x) && (end.y == route.goal.y);
}

battle_file::UnitRecord captureUnitHeader(const Unit & unit, int frame)
{
    battle_file::UnitRecord record;
    record.x = static_cast<int16_t>(unit.position.x);
    record.y = static_cast<int16_t>(unit.position.y);
    record.flags = unit.flags;
    record.movement = unit.movement;
    record.uses = unit.uses;
    record.snapFireShots = unit.snapFireShots;
    record.facing = unit.position.facing;
    record.formationX = unit.formationX;
    record.formationY = unit.formationY;
    record.goalX = static_cast<int16_t>(unit.route.goal.x);
    record.goalY = static_cast<int16_t>(unit.route.goal.y);
    record.runCount = unit.route.count;

    // All eight pairs are persisted, including unused bytes after arrival.
    for (size_t i = 0; i < record.runs.size(); i++)
    {
        const Run run = unit.route.runs.at(i);
        record.runs.at(i) = {.length = run.length, .direction = run.direction};
    }

    record.replacement = unit.replacement != nullptr ? unit.replacement->key : 0;
    record.frame = frame;
    record.id = std::to_underlying(unit.id);
    record.engagements = unit.engagements;
    return record;
}

std::optional<UnitHeader> restoreUnitHeader(LoadLog & log,
                                            const battle_file::UnitRecord & record,
                                            const Session & session,
                                            const Catalog & catalog,
                                            Unit & unit,
                                            int unitSlot)
{
    unit.position = {.x = record.x, .y = record.y, .facing = record.facing};
    unit.flags = record.flags;
    unit.movement = record.movement;
    unit.uses = record.uses;
    unit.snapFireShots = record.snapFireShots;
    unit.formationX = record.formationX;
    unit.formationY = record.formationY;
    unit.route.goal = {.x = record.goalX, .y = record.goalY};
    unit.route.count = record.runCount == 1U ? 1 : 0;

    for (size_t i = 0; i < record.runs.size(); i++)
    {
        const auto [length, direction] = record.runs.at(i);
        unit.route.runs.at(i) = Run{.length = length, .direction = direction};
    }

    if (!restoreReplacement(log, catalog, unit, record.replacement))
    {
        return std::nullopt;
    }

    const int frame = record.frame;
    unit.id = UnitId{record.id};
    unit.engagements = record.engagements;
    const bool parked = isParkedAircraft(session, unit);
    // A walk that was interrupted can leave this flag behind.
    unit.flags &= ~unit_flag::inTransit;

    constexpr int allUnits = board::detachmentSlots * board::unitsPerCard;

    if (!log.inRange("engagements", unit.engagements, INT32_MIN, allUnits) ||
        !log.inRange("unit number", record.id, 0, UINT32_MAX - 1) || !validLocation(log, session, unit, unitSlot, parked))
    {
        return std::nullopt;
    }

    const int mode = board::withHeading(unit.position.facing, 0);
    const bool turning = resumesTurn(session, unit, frame);
    const UnitHeader header{.frame = frame, .parked = parked};

    // The unit stands still after loading. Anything left of an unfinished move is dropped.
    if ((unit.route.count != 0) && !hasRetainedLeg(session, unit))
    {
        unit.route.count = 0;
    }

    if (!keepsFacing(session, unit, frame, turning))
    {
        unit.position.facing = board::standing(board::heading(unit.position.facing));
    }

    // The squad had turned its order, but not its figures.
    if ((squadSize(*unit.unitType) > 1) && (mode == board::advancing) && (frame < board::directions))
    {
        unit.route.heading = frame;
        unit.route.rotating = frame != board::heading(unit.position.facing);
    }

    return header;
}

} // namespace save_io
