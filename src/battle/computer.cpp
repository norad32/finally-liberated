#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace computer_rules
{

constexpr unsigned parked = 0x400000U;
constexpr int distancePenalty = 10;
constexpr int defaultScore = 10;
constexpr int maximumRating = 100;
constexpr int retryLimit = 150;
constexpr unsigned spent = 128U;
constexpr int positionTrials = 152;
constexpr int edgeTrials = 36;
constexpr int blockedCost = 254;
constexpr int initialDistance = 99;
constexpr unsigned outOfAction = unit_flag::inactive | 0x10U;
constexpr int neighborRadius = 8;
constexpr int positionWeight = 50;
constexpr int nearbyBonus = 7;
constexpr int objectiveRadius = 5;
constexpr int outerRadius = 15;
constexpr unsigned influenceMask = 127U;
constexpr int inwardWeight = 8;
constexpr int openTerrain = 6;
constexpr int terrainBonus = 25;
constexpr int terrainMargin = 314;
constexpr int rejectedScore = 999;
constexpr int deploymentThreshold = 12;
constexpr int visibilityMargin = 150;
constexpr unsigned visibilityShift = 7U;
constexpr int initialScore = 9999;
constexpr int approachWeight = 25;
constexpr unsigned skipDetachment = 0xc0U;

} // namespace computer_rules

namespace
{

namespace computer_order
{

constexpr int hold = 0;
constexpr int closeCombatOrder = hold + 1;
constexpr int reposition = closeCombatOrder + 1;
constexpr int wait = reposition + 1;
constexpr int fireOrder = wait + 1;
constexpr int noScore = -1000000;
constexpr unsigned held = 0x80000;

} // namespace computer_order

struct Choices
{
    int move;
    int approach;
    int shot;
    int target;
    int close;
    int contact;
};

int distance(Position left, Position right)
{
    return staggeredDistance(left.x, left.y, right.x, right.y);
}

bool enemy(const Session * session, const Unit * unit, const Unit * other)
{
    return ((other->flags & unit_flag::inactive) == 0U) &&
           (session->faction.at(other->side) != session->faction.at(unit->side));
}

void closeRating(Session * session, Unit * attacker, int i, Choices * c)
{
    const Unit * target = &session->units.at(i);

    if ((distance(attacker->position, target->position) > attacker->unitType->speed) || !hasCloseCombatArt(attacker) ||
        !hasCloseCombatArt(target))
    {
        return;
    }

    const int value = closeCombatValue(attacker, target);

    if (value <= c->close)
    {
        return;
    }

    const int cost = routeCost(session, attacker, target->position.x, target->position.y, true);

    if ((cost != 0) && (cost <= attacker->movement + 1))
    {
        c->close = value;
        c->contact = i;
    }
}

void rateFirstTarget(Choices * c, Unit * attacker, Session * session, bool first, int i, int d, int points)
{
    if (first)
    {
        if ((attacker->flags & computer_rules::parked) == 0U)
        {
            closeRating(session, attacker, i, c);
        }

        if (((points != 0) || ((attacker->flags & computer_rules::parked) == 0U)) &&
            (points - (computer_rules::distancePenalty * d) > c->move))
        {
            c->move = points - (computer_rules::distancePenalty * d);
            c->approach = i;
        }
    }
}

void recordLaterTarget(Session & session, bool first, int target)
{
    if (!first)
    {
        session.battle->laterTarget = target < 0 ? 0 : std::to_underlying(session.units.at(target).id) + 1;
    }
}

/* The first gun also chooses the approach and whether to enter Close Combat. Later guns
   reuse its rating while the chosen distance fits. */
int selectTarget(Game * game, Unit * attacker, const Weapon * weapon, int slot, Choices * c, int * score)
{
    Session * session = &game->session;
    const bool first = c->move == computer_order::noScore;
    const bool indirect = ((weapon->flags & 0xe0000000U) == 0x20000000) || ((weapon->flags & 0x80U) != 0U);
    int best = -1;
    int value = static_cast<int>(!first);
    int range = weapon->range;
    int fallback = -1;
    int spotted = 0;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * t = &session->units.at(i);

        if (!enemy(session, attacker, t))
        {
            continue;
        }

        const int d = distance(attacker->position, t->position);

        if (!first && !weaponReaches(weapon, d))
        {
            continue;
        }

        const int points = targetValue(game, attacker, t, slot);
        /* The initial search rates every enemy. Subsequent searches update the scratch target only
           for enemies in range. */
        attacker->target = i;

        rateFirstTarget(c, attacker, session, first, i, d, points);

        if ((points == 0) || !weaponReaches(weapon, d))
        {
            continue;
        }

        if (((points > value) || ((points == value) && (d < range))) && lineOfSight(&session->map,
                                                                                    attacker->position.x,
                                                                                    attacker->position.y,
                                                                                    sightHeight(*attacker),
                                                                                    t->position.x,
                                                                                    t->position.y,
                                                                                    sightHeight(*t)))
        {
            best = i;
            range = d;
            value = points;
        }
        else if (indirect && ((t->flags & binary::bit(attacker->side)) != 0U) && (points > spotted))
        {
            fallback = i;
            spotted = points;
        }
    }

    if ((best < 0) && (fallback >= 0))
    {
        best = fallback;
        value = spotted;

        if (!first)
        {
            range = distance(attacker->position, session->units.at(best).position);
        }
    }

    if ((c->target < 0) && (best >= 0))
    {
        c->target = best;
        c->shot = value;
    }

    recordLaterTarget(*session, first, best);

    *score = value;
    return best < 0 ? UINT8_MAX : range;
}

void rateWeapon(Game * game, Unit * unit, Choices & c, int & range, int & score, int & total, int & bank)
{
    if (weapon_bank::value(unit->uses, bank) != 0)
    {
        unit->target = -1;
        const WeaponProfile profile = weaponProfile(unit, &bank);

        for (int j = profile.first; j < profile.end; j++)
        {
            if (((unit->flags & unit_flag::shielded) != 0U) && ((unit->disabled_slots & binary::bit(j)) != 0U))
            {
                continue;
            }

            const Weapon * weapon = unitWeapon(unit, j);

            if (weapon == nullptr)
            {
                break;
            }

            if ((c.move == computer_order::noScore) || !weaponReaches(weapon, range))
            {
                range = selectTarget(game, unit, weapon, j, &c, &score);

                if (unit->target < 0)
                {
                    break;
                }
            }

            total += score;
        }
    }
}

int chooseMovement(Unit * unit, Session * session, Choices & c, int & total, int action)
{
    if (c.move == computer_order::noScore)
    {
        if (unit->movement == 0)
        {
            unit->flags |= computer_order::held;
            return 0;
        }

        for (int i = 0; i < session->count; i++)
        {
            if (enemy(session, unit, &session->units.at(i)))
            {
                closeRating(session, unit, i, &c);
            }
        }

        unit->action = c.close > 0 ? computer_order::closeCombatOrder : computer_order::reposition;
        unit->score = c.close > 0 ? c.close : computer_rules::defaultScore;
        unit->target = c.close > 0 ? c.contact : -1;
        return unit->score;
    }

    if ((total != 0) && (c.shot != 0))
    {
        c.move = static_cast<int32_t>(static_cast<uint32_t>(c.move) * static_cast<uint32_t>(total)) / c.shot;
        c.shot = total;
    }

    unit->score = c.shot;
    unit->action = action;
    unit->target = c.target;
    c.move /= 3;

    if (c.move < 0)
    {
        c.move = computer_rules::defaultScore;
    }

    if (c.move > total)
    {
        unit->score = total = c.move;
        unit->action = computer_order::reposition;
        unit->target = c.approach;
    }

    if (c.close > total)
    {
        unit->score = c.close;
        unit->action = computer_order::closeCombatOrder;
        unit->target = c.contact;
    }

    return unit->score;
}

int rateUnit(Game * game, Unit * unit)
{
    Session * session = &game->session;
    unit->score = unit->action = 0;
    unit->target = -1;

    if (((unit->flags & (computer_order::held | unit_flag::embarked)) != 0U) || ((unit->movement == 0) && (unit->uses == 0)))
    {
        return 0;
    }

    /* The detachment's total includes parked aircraft, but no individual rating is installed
       until the plane enters play. */
    if (((unit->flags & unit_flag::destroyed) != 0U) && (unit->position.y == -2))
    {
        return computer_rules::maximumRating;
    }

    /* Rating all four banks leaves the first bank active. */
    session->battle->bank = 0;
    Choices c = {.move = computer_order::noScore, .approach = -1, .target = -1};
    int range = UINT8_MAX;
    int score = 0;
    int total = 0;
    int action = computer_order::fireOrder;

    for (int bank = 0; bank < 4; bank++)
    {
        rateWeapon(game, unit, c, range, score, total, bank);

        if (c.target < 0)
        {
            action++;
        }
    }

    return chooseMovement(unit, session, c, total, action);
}

void widenApproach(const Position & edge, Position & position, int & attempts)
{
    if (attempts > computer_rules::retryLimit)
    {
        if (edge.x == board::wildcard)
        {
            position.y += position.y < board::wildcard ? 1 : -1;
        }
        else
        {
            position.x += position.x < board::wildcard ? 1 : -1;
        }

        attempts = 0;
    }
}

} // namespace

namespace air_support
{

/* Entry is randomized along the deployment edge, but the initial flight bearing always
   follows player zero's faction. */
Unit * launchAircraft(Game * game)
{
    Session * session = &game->session;

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit->side != session->turn) || unit->detached || ((unit->unitType->flags & unit_type_flag::strikeCraft) == 0U) ||
            ((unit->flags & unit_flag::destroyed) == 0U) || ((unit->flags & computer_order::held) != 0U) || (unit->uses == 0) ||
            ((session->detachmentFlags.at(unit->side).at(unit->detachment) & computer_rules::spent) != 0U))
        {
            continue;
        }

        const Position edge = playerEdge(session, unit->side);
        Position position = boundaryCell(session, edge);
        int attempts = 0;

        for (int trial = 0; trial < computer_rules::positionTrials * computer_rules::edgeTrials; trial++)
        {
            const char * site = edge.x == board::wildcard ? "launch_aircraft:1" : "launch_aircraft:2";
            const int axis = 10 + (battleDrawAt(&game->rng, site) % 50);

            if (edge.x == board::wildcard)
            {
                position.x = axis;
            }
            else
            {
                position.y = axis;
            }

            if (placementCost(session, unit, position.x, position.y, true) < computer_rules::blockedCost)
            {
                position.facing =
                    board::standing(session->faction.at(unit->side) == session->faction.front() ? 2 : board::west);
                unit->flags &= ~unit_flag::destroyed;
                unit->position = position;
                unit->route = Route{.goal = position};
                unit->recall_frame = 0;
                unit->returning = {};
                unit->altitude = board::cruiseAltitude;
                scanVisibility(session, unit);
                return unit;
            }

            widenApproach(edge, position, attempts);

            attempts++;
        }

        break;
    }

    return nullptr;
}

/* The return pose and the logical facing are independent. */
void recall(Session * session)
{
    Unit * unit = session->battle->sortie;

    if (unit == nullptr)
    {
        return;
    }

    if (!unit->detached)
    {
        unit->flags |= computer_order::held | unit_flag::destroyed;
        unit->recall_frame = board::standing(session->faction.at(unit->side) == session->faction.front() ? board::west : 2);
        constexpr int eastEdge = 2'240;
        const int x = unit->position.x * board::tilePixels;
        const int edge = board::heading(unit->recall_frame) == board::west ? 0 : eastEdge;
        const int distance = abs(x - edge);
        unit->returning = {
            .x = x,
            .ground = groundY(&session->map, unit->position),
            .distance = distance,
            .remaining = distance,
            .delay = 1,
        };
        unit->position.x = 0;
        unit->position.y = -2;
        unit->route = Route{.goal = unit->position};
    }

    session->battle->sortie = nullptr;
}

} // namespace air_support

namespace
{

using air_support::recall;

void objectiveGoal(Session * session, Unit * unit)
{
    const Region * region = battleRegion(session);
    int best = computer_rules::initialDistance;
    bool contested = false;

    for (int i = static_cast<int>(region->objective_count) - 1; i >= 0; i--)
    {
        const Position goal = {
            .x = static_cast<int32_t>(region->objectives.at(i).front()),
            .y = static_cast<int32_t>(region->objectives.at(i).at(1)),
            .facing = 0,
        };
        const bool friendly = session->objective_owner.at(i) == session->faction.at(unit->side) - 1700;

        if ((contested || friendly) && (distance(unit->position, goal) >= best))
        {
            continue;
        }

        const int cost = routeCost(session, unit, goal.x, goal.y, false);

        if ((cost == 0) || ((contested || friendly) && (cost - 1 >= best)))
        {
            continue;
        }

        best = cost - 1;
        contested |= !friendly;
        unit->route.goal = goal;
    }
}

int indexOf(const Map * map, Position position)
{
    return (position.x * map->height) + position.y + map_limits::rowBias;
}

void scoreNeighbors(const Session * session, Position position, const Unit * unit, int & score)
{
    int nearby = 0;

    for (int i = session->count - 1; i >= 0; i--)
    {
        const Unit * other = &session->units.at(i);

        if ((other == unit) || (other->side != unit->side) || (other->position.y < 0) ||
            ((other->flags & computer_rules::outOfAction) != 0U))
        {
            continue;
        }

        const int d = distance(position, other->position);

        if (d > computer_rules::neighborRadius)
        {
            continue;
        }

        if (d <= 1)
        {
            score -= computer_rules::positionWeight;
        }
        else if (nearby < 3)
        {
            score += computer_rules::nearbyBonus;
        }

        nearby++;
    }

    const Region * region = battleRegion(session);

    for (unsigned i = 0; i < region->objective_count; i++)
    {
        const int d = staggeredDistance(position.x,
                                        position.y,
                                        static_cast<int32_t>(region->objectives.at(i).front()),
                                        static_cast<int32_t>(region->objectives.at(i).at(1)));

        if (d <= computer_rules::objectiveRadius)
        {
            score += computer_rules::positionWeight;
        }

        if (session->objective_owner.at(i) == session->faction.at(unit->side) - faction_id::imperial)
        {
            continue;
        }

        if (d <= computer_rules::defaultScore)
        {
            score += computer_rules::positionWeight;
        }

        if (d <= computer_rules::outerRadius)
        {
            score += computer_rules::positionWeight;
        }
    }
}

/* The pruning thresholds precede the progress bonus. Adjacent allies consume one of the
   same three slots as the spacing bonus. */
int scoreTile(const Session * session, const Unit * unit, Position position, int radius, int minimum, int threshold)
{
    Battle * battle = session->battle.get();
    const Map * map = &session->map;
    const int idx = indexOf(map, position);
    int score = -computer_rules::defaultScore *
                abs(binary::masked(battle->influence.at(idx), computer_rules::influenceMask) - battle->pressure);
    /* The incumbent score selects the search mode. Two friendly objectives can drive pressure
       to -100, so a movement scan can hit the deployment sentinel on the next candidate. */
    const bool deployment = threshold == -1000;

    if (deployment)
    {
        const Position edge = playerEdge(session, unit->side);
        const int inward = 21 - abs((edge.x == 35 ? position.y : position.x) - 35);
        score = inward > 0 ? inward * computer_rules::inwardWeight : 0;
    }

    const int terrain = board::terrainKind(map->cells.at(idx).terrain);

    if ((terrain == 1) || (terrain == 3) || (terrain == computer_rules::openTerrain))
    {
        score += computer_rules::terrainBonus;
    }

    if (score + computer_rules::terrainMargin < threshold)
    {
        return -computer_rules::rejectedScore;
    }

    scoreNeighbors(session, position, unit, score);

    if (deployment && (score < computer_rules::deploymentThreshold))
    {
        return score;
    }

    if (score + computer_rules::visibilityMargin < threshold)
    {
        return -computer_rules::rejectedScore;
    }

    const int area = tileSight(map, position.x, position.y, radius, minimum, battle->influence.data());

    if (area != 0)
    {
        int visible = 0;

        for (int i = 0; i < map->width * map->height; i++)
        {
            visible += battle->influence.at(i) >> computer_rules::visibilityShift;
        }

        score += (board::percent * visible / area) + visibleThreat(session, unit->side, battle->influence.data());
    }

    return score;
}

void rankMove(Game * game, Unit * unit)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if (unit->target >= 0)
    {
        targetSight(&session->map, unit, session->units.at(unit->target).position, battle->influence.data());
        seekCover(session, unit);
    }
    else
    {
        objectiveGoal(session, unit);
    }

    int radius{};
    int minimum{};
    weaponBounds(unit, &radius, &minimum);
    Position best = unit->position;
    const Position goal = unit->route.goal;
    const int remaining = distance(best, goal);
    int high = scoreTile(session, unit, best, radius, minimum, -computer_rules::initialScore);
    findRoute(session, unit, best.x, best.y, true, false);

    for (int y = -map_limits::rowBias; y < session->map.height - map_limits::rowBias; y++)
    {
        for (int x = 0; x < session->map.width; x++)
        {
            const Position position = {.x = x, .y = y, .facing = 0};
            const int cost = battle->scores.at(indexOf(&session->map, position));

            if ((cost <= 1) || (cost > unit->movement + 1))
            {
                continue;
            }

            serviceEvents(game);
            int score = scoreTile(session, unit, position, radius, minimum, high);

            if (remaining != 0)
            {
                score += (remaining - distance(position, goal)) * computer_rules::approachWeight;
            }

            if (score > high)
            {
                best = position;
                high = score;
            }
        }
    }

    if (high == -1)
    {
        return;
    }

    if ((best.x != unit->position.x) || (best.y != unit->position.y))
    {
        computerMove(game, unit, best.x, best.y);
        return;
    }

    if (((unit->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry) && !unit->covered &&
        (unit->movement >= unit->unitType->speed) && coverAllowed(&session->map, best.x, best.y))
    {
        unit->digging = true;
        scatterSquadMembers(unit, &game->rng);
        unit->movement = 0;
        session->action_mode = 1;
    }
    else
    {
        unit->flags |= computer_order::held;
    }
}

} // namespace

namespace
{

void rateDetachment(Game * game, Session * session, int detachment, Unit *& best, int & total)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * left = &session->units.at(i);

        if ((left->side != session->turn) || (left->detachment != detachment) || left->detached)
        {
            continue;
        }

        serviceEvents(game);
        findRoute(session, left, left->position.x, left->position.y, true, true);

        /* Restoring projected detachment mates to their live anchors drops the previous step's
           reservation bit. */
        for (int j = 0; j < session->count; j++)
        {
            Unit * mate = &session->units.at(j);

            if ((mate == left) || (mate->side != left->side) || (mate->detachment != detachment))
            {
                continue;
            }

            if (distance(mate->position, mate->route.goal) != 0)
            {
                mate->reserved = false;
                mate->stripped = false;
            }
        }

        total += rateUnit(game, left);

        if (left->score > ((best != nullptr) ? best->score : 0))
        {
            best = left;
        }
    }
}

void executeOrder(Game * game, Session * session, Battle * battle, Unit * best)
{
    if ((battle->sortie != nullptr) && (battle->sortie->uses == 0))
    {
        recall(session);
        return;
    }

    best->route.count = 0;

    if ((battle->lastUnitIndex == session->selected) && (best->uses == battle->last_uses) &&
        (best->movement == battle->last_movement))
    {
        best->flags |= computer_order::held;
        recall(session);
        return;
    }

    battle->lastUnitIndex = session->selected;
    battle->last_uses = best->uses;
    battle->last_movement = best->movement;

    if (best == battle->sortie)
    {
        rateUnit(game, best);
    }
    else
    {
        recall(session);
    }

    if ((best->action == computer_order::reposition) && (best == battle->sortie))
    {
        if (best->target < 0)
        {
            recall(session);
            return;
        }

        targetSight(&session->map, best, session->units.at(best->target).position, battle->influence.data());
        seekCover(session, best);
        const Position goal = best->route.goal;

        if ((distance(goal, best->position) == 0) || !computerMove(game, best, goal.x, goal.y))
        {
            recall(session);
        }
    }
    else if (best->action == computer_order::reposition)
    {
        rankMove(game, best);
    }
    else if ((best->action == computer_order::closeCombatOrder) && (best->target >= 0))
    {
        chargeTarget(game, best, &session->units.at(best->target));
    }
    else if ((best->action >= computer_order::fireOrder) && (best->action < computer_order::fireOrder + 4) &&
             (best->target >= 0))
    {
        battle->bank = best->action - computer_order::fireOrder;

        if (!fireBank(game, best, &session->units.at(best->target), battle->bank, false))
        {
            best->flags |= computer_order::held;
        }
    }
    else
    {
        best->flags |= computer_order::held;
    }
}

// Sequential turns choose the cheapest unlocked detachment, shared turns
// the most expensive. A tie keeps the first detachment in list order.
int chooseDetachment(const Session & session, bool shared)
{
    const auto & cards = session.turn != 0 ? session.opponent : session.local;
    const auto & flags = session.detachmentFlags.at(session.turn);
    int detachment = -1;
    int price = shared ? 0 : INT_MAX;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        const auto * card = cards.at(i);

        if ((card == nullptr) || ((flags.at(i) & computer_rules::skipDetachment) != 0U) ||
            (shared ? card->price <= price : card->price >= price))
        {
            continue;
        }

        detachment = i;
        price = card->price;
    }

    return detachment;
}

} // namespace

void computerOrder(Game * game)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    session->moveInFormation = false;

    /* Check for opposition before every order. A reaction shot can exhaust the computer's
       points during its own turn. */
    if ((session->review != 0) || (session->points == 0) || (session->enemy_points == 0))
    {
        advancePlayer(game);
        return;
    }

    /* Finishing an order restores the default pointer. An early unopposed return leaves the
       outgoing map pointer intact. */
    session->pointer = 0;

    if ((battle->sortie != nullptr) && battle->sortie->detached)
    {
        battle->sortie = nullptr;
    }

    enemySight(session, session->turn, battle->influence.data());
    battle->pressure = fieldPressure(session, session->turn, battle->influence.data());
    const bool shared = game->shared_turn != 0;
    const bool committed = shared && (session->action_mode == 1);
    const int detachment = committed ? session->units.at(session->selected).detachment : chooseDetachment(*session, shared);

    if (detachment < 0)
    {
        recall(session);
        advancePlayer(game);
        return;
    }

    Unit * best = nullptr;
    int total = 0;

    rateDetachment(game, session, detachment, best, total);

    if ((total <= 0) && !committed)
    {
        session->detachmentFlags.at(session->turn).at(detachment) |= computer_rules::spent;
        return;
    }

    if (best == nullptr)
    {
        if ((battle->sortie == nullptr) && (!shared || !battle->strikeUsed))
        {
            battle->sortie = air_support::launchAircraft(game);
            battle->strikeUsed = shared && (battle->sortie != nullptr);
        }

        best = battle->sortie;

        if (best == nullptr)
        {
            advancePlayer(game);
            return;
        }
    }

    session->selected = session->unitIndex(best);
    battle->no_selection = false;

    executeOrder(game, session, battle, best);
}
