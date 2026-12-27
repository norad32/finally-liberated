#include "fl/battle/ai.hpp"
#include "battle/ai/ai.hpp"
#include "battle/ai/threat.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/deployment/placement.hpp"
#include "battle/map/sight.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/movement/travel_cost.hpp"
#include "battle/movement/withdraw.hpp"
#include "battle/units/weapons.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/search.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <tuple>
#include <utility>

namespace ai_rules
{

constexpr int distancePenalty = 10;
constexpr int defaultScore = 10;
constexpr int maximumRating = 100;
constexpr int retryLimit = 150;
constexpr int positionTrials = 152;
constexpr int edgeTrials = 36;
constexpr int initialDistance = 99;
constexpr unsigned outOfAction = unit_flag::inactive | unit_flag::retreating;
constexpr unsigned influenceMask = 127U;
constexpr int terrainMargin = 314;
constexpr int rejectedScore = 999;
constexpr int deploymentThreshold = 12;
constexpr int visibilityMargin = 150;
constexpr unsigned visibilityShift = 7U;
constexpr int initialScore = 9999;
constexpr int approachWeight = 25;
constexpr unsigned skipDetachment = detachment_flag::empty | detachment_flag::spent;

} // namespace ai_rules

namespace
{

namespace ai_order
{

constexpr int hold = 0;
constexpr int closeCombatOrder = hold + 1;
constexpr int reposition = closeCombatOrder + 1;
constexpr int wait = reposition + 1;
constexpr int fireOrder = wait + 1;
constexpr int noScore = -1000000;
constexpr unsigned held = unit_flag::cargo; // The unit gets no more orders this turn.

} // namespace ai_order

struct Choices
{
    int move{ai_order::noScore};
    int approach{-1};
    int shot{};
    int target{-1};
    int close{};
    int contact{};
    int scanned{-1}; // The last enemy looked at.
    int range{UINT8_MAX};
    int score{};
    int total{};
    std::optional<uint32_t> laterTarget;
};

void pauseSearch(BattleGame & game)
{
    if (game.searchStep != nullptr)
    {
        game.searchStep(game);
    }
}

int distance(Position left, Position right)
{
    return staggeredDistance(left.x, left.y, right.x, right.y);
}

bool enemy(const MatchState * session, const Unit * unit, const Unit * other)
{
    return ((other->flags & unit_flag::inactive) == 0U) && hostile(*session, other->side, unit->side);
}

bool canFight(const Unit & unit)
{
    return (unit.timing != nullptr) && (unit.timing->closeCombat.at(unit.dugIn ? 1 : 0).front().count != 0);
}

void closeRating(MatchState * session, Unit * attacker, int i, Choices * c)
{
    const Unit * target = &session->units.at(i);

    if ((distance(attacker->position, target->position) > attacker->unitType->speed) || !canFight(*attacker) ||
        !canFight(*target))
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

void rateFirstTarget(Choices * c, Unit * attacker, MatchState * session, bool first, int i, int d, int points)
{
    if (first)
    {
        if ((attacker->flags & unit_flag::strikeCraft) == 0U)
        {
            closeRating(session, attacker, i, c);
        }

        if (((points != 0) || ((attacker->flags & unit_flag::strikeCraft) == 0U)) &&
            (points - (ai_rules::distancePenalty * d) > c->move))
        {
            c->move = points - (ai_rules::distancePenalty * d);
            c->approach = i;
        }
    }
}

void recordLaterTarget(const MatchState & session, bool first, int target, Choices & c)
{
    if (!first)
    {
        c.laterTarget = target < 0 ? 0 : std::to_underlying(session.units.at(target).id) + 1;
    }
}

/* The first gun also chooses the approach and whether to enter Close Combat. Later guns
   reuse its rating while the chosen distance fits. */
void selectTarget(MatchState * session, Dice dice, Unit * attacker, const Weapon * weapon, int slot, Choices * c)
{
    const bool first = c->move == ai_order::noScore;
    const bool indirect = !weapon->needsLineOfSight();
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

        const int points = targetValue(*session, dice, attacker, t, slot);
        /* The initial search rates every enemy. Subsequent searches update the scratch target only
           for enemies in range. */
        c->scanned = i;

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

    recordLaterTarget(*session, first, best, *c);
    c->score = value;
    c->range = best < 0 ? UINT8_MAX : range;
}

void rateWeapon(MatchState & session, Dice dice, Unit * unit, Choices & c, int bank)
{
    if (weapon_bank::value(unit->uses, bank) != 0)
    {
        c.scanned = -1;
        const WeaponProfile profile = weaponProfile(*unit, bank);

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

            if ((c.move == ai_order::noScore) || !weaponReaches(weapon, c.range))
            {
                selectTarget(&session, dice, unit, weapon, j, &c);

                if (c.scanned < 0)
                {
                    break;
                }
            }

            c.total += c.score;
        }
    }
}

Assessment chooseAction(MatchState & session, Unit & unit, Choices & c, int fireAction)
{
    Assessment result = {.target = c.scanned, .weaponsRated = true, .laterTarget = c.laterTarget};

    if (c.move == ai_order::noScore)
    {
        if (unit.movement == 0)
        {
            result.holds = true;
            return result;
        }

        for (int i = 0; i < session.count; i++)
        {
            if (enemy(&session, &unit, &session.units.at(i)))
            {
                closeRating(&session, &unit, i, &c);
            }
        }

        result.rating.action = c.close > 0 ? ai_order::closeCombatOrder : ai_order::reposition;
        result.total = result.rating.score = c.close > 0 ? c.close : ai_rules::defaultScore;
        result.target = c.close > 0 ? c.contact : -1;
        return result;
    }

    if ((c.total != 0) && (c.shot != 0))
    {
        c.move = static_cast<int32_t>(static_cast<uint32_t>(c.move) * static_cast<uint32_t>(c.total)) / c.shot;
        c.shot = c.total;
    }

    result.rating = {.action = fireAction, .score = c.shot};
    result.target = c.target;
    c.move /= 3;

    if (c.move < 0)
    {
        c.move = ai_rules::defaultScore;
    }

    if (c.move > c.total)
    {
        c.total = c.move;
        result.rating = {.action = ai_order::reposition, .score = c.move};
        result.target = c.approach;
    }

    if (c.close > c.total)
    {
        result.rating = {.action = ai_order::closeCombatOrder, .score = c.close};
        result.target = c.contact;
    }

    result.total = result.rating.score;
    return result;
}

} // namespace

Assessment assessUnit(MatchState & session, Dice dice, Unit & unit)
{
    if (((unit.flags & (ai_order::held | unit_flag::embarked)) != 0U) || ((unit.movement == 0) && (unit.uses == 0)))
    {
        return {};
    }

    /* The detachment's total includes parked aircraft, but no individual rating is installed
       until the plane enters play. */
    if (((unit.flags & unit_flag::destroyed) != 0U) && (unit.position.y == -2))
    {
        return {.total = ai_rules::maximumRating};
    }

    Choices c;
    int action = ai_order::fireOrder;

    for (int bank = 0; bank < 4; bank++)
    {
        rateWeapon(session, dice, &unit, c, bank);

        if (c.target < 0)
        {
            action++;
        }
    }

    return chooseAction(session, unit, c, action);
}

namespace
{

int rateUnit(BattleGame & game, Unit & unit)
{
    MatchState & session = game.session;
    const Assessment result = assessUnit(session, Dice{game.rng}, unit);
    session.ratingOf(unit) = result.rating;
    unit.target = result.target;

    if (result.holds)
    {
        unit.flags |= ai_order::held;
    }

    if (result.weaponsRated)
    {
        session.battle->bank = 0;
    }

    session.battle->laterTarget = result.laterTarget.value_or(session.battle->laterTarget);
    return result.total;
}

void widenApproach(const Position & edge, Position & position, int & attempts)
{
    if (attempts > ai_rules::retryLimit)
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
Unit * launchAircraft(BattleGame * game)
{
    MatchState * session = &game->session;

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit->side != session->turn) || unit->detached || ((unit->unitType->flags & unit_type_flag::strikeCraft) == 0U) ||
            ((unit->flags & unit_flag::destroyed) == 0U) || ((unit->flags & ai_order::held) != 0U) || (unit->uses == 0) ||
            ((session->armies.at(unit->side).detachmentFlags.at(unit->detachment) & detachment_flag::spent) != 0U))
        {
            continue;
        }

        const Position edge = playerEdge(session, unit->side);
        Position position = boundaryCell(session, edge);
        int attempts = 0;

        for (int trial = 0; trial < ai_rules::positionTrials * ai_rules::edgeTrials; trial++)
        {
            const char * site = edge.x == board::wildcard ? "launch_aircraft:1" : "launch_aircraft:2";
            const int axis = 10 + (Dice{game->rng}.roll(site) % 50);

            if (edge.x == board::wildcard)
            {
                position.x = axis;
            }
            else
            {
                position.y = axis;
            }

            if (placementCost(session, unit, position.x, position.y, true) < placement_rules::blockedCost)
            {
                position.facing = board::standing(hostile(*session, unit->side, 0) ? board::west : 2);
                unit->flags &= ~unit_flag::destroyed;
                unit->position = position;
                unit->route = Route{.goal = position};
                unit->recall_frame = 0;
                session->viewOf(*unit).returning = {};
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
void recall(MatchState * session)
{
    Unit * unit = session->battle->sortie;

    if (unit == nullptr)
    {
        return;
    }

    if (!unit->detached)
    {
        unit->flags |= ai_order::held | unit_flag::destroyed;
        unit->recall_frame = board::standing(hostile(*session, unit->side, 0) ? 2 : board::west);
        constexpr int eastEdge = 2'240;
        const int x = unit->position.x * board::tilePixels;
        const int edge = board::heading(unit->recall_frame) == board::west ? 0 : eastEdge;
        const int distance = abs(x - edge);
        session->viewOf(*unit).returning = {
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

bool endStrike(BattleGame & game)
{
    MatchState & session = game.session;
    Battle & battle = *session.battle;

    if (battle.priorSelection < 0)
    {
        return false;
    }

    recall(&session);
    session.selected = std::exchange(battle.priorSelection, -1);
    const Unit & unit = session.units.at(session.selected);
    battle.no_selection = unit.detached;

    if (!unit.detached)
    {
        battle.bank = weapon_bank::selection(unit.uses);
        aimSelected(game);
    }

    game.events(battle_event::StrikeEnded{.unitIndex = session.selected});
    return true;
}

} // namespace air_support

namespace
{

void give(BattleGame & game, const Command & command)
{
    std::ignore = submit(game, command);
}

void hold(BattleGame & game, const Unit & unit)
{
    give(game, battle_command::Hold{.unitIndex = game.session.unitIndex(&unit)});
}

void recall(BattleGame & game)
{
    give(game, battle_command::RecallAircraft{});
}

bool move(BattleGame & game, const Unit & unit, Position goal)
{
    return submit(game, battle_command::Move{.unitIndex = game.session.unitIndex(&unit), .goal = goal}).has_value();
}

void objectiveGoal(MatchState * session, Unit * unit)
{
    const Region * region = battleRegion(session);
    int best = ai_rules::initialDistance;
    bool contested = false;

    for (int i = static_cast<int>(region->objective_count) - 1; i >= 0; i--)
    {
        const Position goal = {
            .x = static_cast<int32_t>(region->objectives.at(i).front()),
            .y = static_cast<int32_t>(region->objectives.at(i).at(1)),
            .facing = 0,
        };
        const bool friendly = session->objective_owner.at(i) == session->armies.at(unit->side).faction - faction_id::imperial;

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

void scoreSurroundings(const MatchState * session, Position position, const Unit * unit, int & score)
{
    score += spacingScore(*session, *unit, position, ai_rules::outOfAction);
    const Region * region = battleRegion(session);

    for (unsigned i = 0; i < region->objective_count; i++)
    {
        const int d = staggeredDistance(position.x,
                                        position.y,
                                        static_cast<int32_t>(region->objectives.at(i).front()),
                                        static_cast<int32_t>(region->objectives.at(i).at(1)));

        if (d <= placement_rules::objectiveRadius)
        {
            score += placement_rules::positionWeight;
        }

        if (session->objective_owner.at(i) == session->armies.at(unit->side).faction - faction_id::imperial)
        {
            continue;
        }

        if (d <= placement_rules::middleRadius)
        {
            score += placement_rules::positionWeight;
        }

        if (d <= placement_rules::outerRadius)
        {
            score += placement_rules::positionWeight;
        }
    }
}

/* The pruning thresholds precede the progress bonus. Adjacent allies consume one of the
   same three slots as the spacing bonus. */
int scoreTile(MatchState * session, const Unit * unit, Position position, int radius, int minimum, int threshold)
{
    const Map * map = &session->map;
    const int idx = cellIndex(*map, position.x, position.y);
    int score = -ai_rules::defaultScore *
                abs(binary::masked(session->search.influence.at(idx), ai_rules::influenceMask) - session->search.pressure);
    /* The incumbent score selects the search mode. Two friendly objectives can drive pressure
       to -100, so a movement scan can hit the deployment sentinel on the next candidate. */
    const bool deployment = threshold == -1000;

    if (deployment)
    {
        const Position edge = playerEdge(session, unit->side);
        const int inward = 21 - abs((edge.x == 35 ? position.y : position.x) - 35);
        score = inward > 0 ? inward * placement_rules::inwardWeight : 0;
    }

    const int terrain = board::terrainKind(map->cells.at(idx).terrain);

    if ((terrain == 1) || (terrain == 3) || (terrain == board::buildingTerrain))
    {
        score += placement_rules::terrainBonus;
    }

    if (score + ai_rules::terrainMargin < threshold)
    {
        return -ai_rules::rejectedScore;
    }

    scoreSurroundings(session, position, unit, score);

    if (deployment && (score < ai_rules::deploymentThreshold))
    {
        return score;
    }

    if (score + ai_rules::visibilityMargin < threshold)
    {
        return -ai_rules::rejectedScore;
    }

    const int area = tileSight(map, position.x, position.y, radius, minimum, session->search.influence.data());

    if (area != 0)
    {
        int visible = 0;

        for (int i = 0; i < map->width * map->height; i++)
        {
            visible += session->search.influence.at(i) >> ai_rules::visibilityShift;
        }

        score += (board::percent * visible / area) + visibleThreat(session, unit->side, session->search.influence.data());
    }

    return score;
}

void rankMove(BattleGame * game, Unit * unit)
{
    MatchState * session = &game->session;

    if (unit->target >= 0)
    {
        targetSight(&session->map, unit, session->units.at(unit->target).position, session->search.influence.data());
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
    int high = scoreTile(session, unit, best, radius, minimum, -ai_rules::initialScore);
    findRoute(session, unit, best.x, best.y, true, false);

    for (int y = -map_limits::rowBias; y < session->map.height - map_limits::rowBias; y++)
    {
        for (int x = 0; x < session->map.width; x++)
        {
            const Position position = {.x = x, .y = y, .facing = 0};
            const int cost = session->search.routeCosts.at(cellIndex(session->map, position.x, position.y));

            if ((cost <= 1) || (cost > unit->movement + 1))
            {
                continue;
            }

            pauseSearch(*game);
            int score = scoreTile(session, unit, position, radius, minimum, high);

            if (remaining != 0)
            {
                score += (remaining - distance(position, goal)) * ai_rules::approachWeight;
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
        std::ignore = move(*game, *unit, best);
    }
    else if (!submit(*game, battle_command::DigIn{.unitIndex = session->unitIndex(unit)}))
    {
        hold(*game, *unit);
    }
}

} // namespace

namespace
{

void rateDetachment(BattleGame * game, MatchState * session, int detachment, Unit *& best, int & total)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * left = &session->units.at(i);

        if ((left->side != session->turn) || (left->detachment != detachment) || left->detached)
        {
            continue;
        }

        pauseSearch(*game);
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

        total += rateUnit(*game, *left);

        if (session->ratingOf(*left).score > ((best != nullptr) ? session->ratingOf(*best).score : 0))
        {
            best = left;
        }
    }
}

void executeOrder(BattleGame * game, MatchState * session, Battle * battle, Unit * best)
{
    if ((battle->sortie != nullptr) && (battle->sortie->uses == 0))
    {
        recall(*game);
        return;
    }

    best->route.count = 0;

    if ((battle->lastUnitIndex == session->selected) && (best->uses == battle->last_uses) &&
        (best->movement == battle->last_movement))
    {
        hold(*game, *best);
        recall(*game);
        return;
    }

    battle->lastUnitIndex = session->selected;
    battle->last_uses = best->uses;
    battle->last_movement = best->movement;

    if (best == battle->sortie)
    {
        rateUnit(*game, *best);
    }
    else
    {
        recall(*game);
    }

    const int action = session->ratingOf(*best).action;

    if ((action == ai_order::reposition) && (best == battle->sortie))
    {
        if (best->target < 0)
        {
            recall(*game);
            return;
        }

        targetSight(&session->map, best, session->units.at(best->target).position, session->search.influence.data());
        seekCover(session, best);
        const Position goal = best->route.goal;

        if ((distance(goal, best->position) == 0) || !move(*game, *best, goal))
        {
            recall(*game);
        }
    }
    else if (action == ai_order::reposition)
    {
        rankMove(game, best);
    }
    else if ((action == ai_order::closeCombatOrder) && (best->target >= 0))
    {
        give(*game, battle_command::Charge{.unitIndex = session->unitIndex(best), .target = best->target});
    }
    else if ((action >= ai_order::fireOrder) && (action < ai_order::fireOrder + 4) && (best->target >= 0))
    {
        const battle_command::Fire fire = {
            .unitIndex = session->unitIndex(best),
            .bank = action - ai_order::fireOrder,
            .target = best->target,
        };

        if (!submit(*game, fire))
        {
            hold(*game, *best);
        }
    }
    else
    {
        hold(*game, *best);
    }
}

// Sequential turns choose the cheapest unlocked detachment, shared turns
// the most expensive. A tie keeps the first detachment in list order.
int chooseDetachment(const MatchState & session, bool shared)
{
    const auto & cards = session.armies.at(session.turn).cards;
    const auto & flags = session.armies.at(session.turn).detachmentFlags;
    int detachment = -1;
    int price = shared ? 0 : INT_MAX;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        const auto * card = cards.at(i);

        if ((card == nullptr) || ((flags.at(i) & ai_rules::skipDetachment) != 0U) ||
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

void aiOrder(BattleGame * game)
{
    MatchState * session = &game->session;
    Battle * battle = session->battle.get();
    session->moveInFormation = false;

    /* Check for opposition before every order. A reaction shot can exhaust the AI's
       points during its own turn. */
    if ((session->review != 0) || !isContested(*session))
    {
        give(*game, battle_command::EndTurn{});
        return;
    }

    /* Finishing an order restores the default pointer. An early unopposed return leaves the
       outgoing map pointer intact. */
    game->events(battle_event::AiDecides{});

    if ((battle->sortie != nullptr) && battle->sortie->detached)
    {
        battle->sortie = nullptr;
    }

    enemySight(session, session->turn, session->search.influence.data());
    session->search.pressure = fieldPressure(session, session->turn, session->search.influence.data());
    const bool shared = game->shared_turn != 0;
    const bool committed = shared && (session->action_mode == 1);
    const int detachment = committed ? session->units.at(session->selected).detachment : chooseDetachment(*session, shared);

    if (detachment < 0)
    {
        recall(*game);
        give(*game, battle_command::EndTurn{});
        return;
    }

    Unit * best = nullptr;
    int total = 0;

    rateDetachment(game, session, detachment, best, total);

    if ((total <= 0) && !committed)
    {
        give(*game, battle_command::FinishDetachment{.detachment = detachment});
        return;
    }

    if (best == nullptr)
    {
        if (battle->sortie == nullptr)
        {
            give(*game, battle_command::CallAircraft{});
        }

        best = battle->sortie;

        if (best == nullptr)
        {
            give(*game, battle_command::EndTurn{});
            return;
        }
    }

    session->selected = session->unitIndex(best);
    battle->no_selection = false;

    executeOrder(game, session, battle, best);
}
