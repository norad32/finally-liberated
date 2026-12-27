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
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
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

namespace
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

namespace
{

constexpr int holdOrder = 0;
constexpr int closeCombatOrder = holdOrder + 1;
constexpr int repositionOrder = closeCombatOrder + 1;
constexpr int waitOrder = repositionOrder + 1;
constexpr int fireOrder = waitOrder + 1;
constexpr int noScore = -1000000;

} // namespace

struct Choices
{
    int move{noScore};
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

bool enemy(const Battlefield & battlefield, const Unit & unit, const Unit & other)
{
    return other.isActive() && hostile(battlefield, other.side, unit.side);
}

bool canFight(const Unit & unit)
{
    return (unit.timing != nullptr) && (unit.timing->closeCombat.at(unit.dugIn ? 1 : 0).front().count != 0);
}

void closeRating(Battlefield & battlefield, Unit & attacker, int i, Choices * c)
{
    const Unit & target = battlefield.units.at(i);

    if ((staggeredDistance(attacker.position, target.position) > attacker.unitType->speed) || !canFight(attacker) ||
        !canFight(target))
    {
        return;
    }

    const int value = closeCombatValue(attacker, target);

    if (value <= c->close)
    {
        return;
    }

    const int cost = routeCost(battlefield, attacker, target.position.x, target.position.y, true);

    if ((cost != 0) && (cost <= attacker.movement + 1))
    {
        c->close = value;
        c->contact = i;
    }
}

void rateFirstTarget(Choices * c, Unit & attacker, Battlefield & battlefield, bool first, int i, int d, int points)
{
    if (first)
    {
        if ((attacker.flags & unit_flag::strikeCraft) == 0U)
        {
            closeRating(battlefield, attacker, i, c);
        }

        if (((points != 0) || ((attacker.flags & unit_flag::strikeCraft) == 0U)) && (points - (distancePenalty * d) > c->move))
        {
            c->move = points - (distancePenalty * d);
            c->approach = i;
        }
    }
}

void recordLaterTarget(const Battlefield & battlefield, bool first, int target, Choices & c)
{
    if (!first)
    {
        c.laterTarget = target < 0 ? 0 : std::to_underlying(battlefield.units.at(target).id) + 1;
    }
}

/* The first gun also chooses the approach and whether to enter Close Combat. Later guns
   reuse its rating while the chosen distance fits. */
void selectTarget(Battlefield & battlefield, Dice dice, Unit & attacker, const Weapon & weapon, int slot, Choices * c)
{
    const bool first = c->move == noScore;
    const bool indirect = !weapon.needsLineOfSight();
    int best = -1;
    int value = static_cast<int>(!first);
    int range = weapon.range;
    int fallback = -1;
    int spotted = 0;

    for (int i = 0; i < battlefield.count; i++)
    {
        const Unit & target = battlefield.units.at(i);

        if (!enemy(battlefield, attacker, target))
        {
            continue;
        }

        const int d = staggeredDistance(attacker.position, target.position);

        if (!first && !weaponReaches(weapon, d))
        {
            continue;
        }

        const int points = targetValue(battlefield, dice, attacker, target, slot);
        /* The initial search rates every enemy. Subsequent searches update the scratch target only
           for enemies in range. */
        c->scanned = i;

        rateFirstTarget(c, attacker, battlefield, first, i, d, points);

        if ((points == 0) || !weaponReaches(weapon, d))
        {
            continue;
        }

        if (((points > value) || ((points == value) && (d < range))) && hasLineOfSight(battlefield.map, attacker, target))
        {
            best = i;
            range = d;
            value = points;
        }
        else if (indirect && ((target.flags & binary::bit(attacker.side)) != 0U) && (points > spotted))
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
            range = staggeredDistance(attacker.position, battlefield.units.at(best).position);
        }
    }

    if ((c->target < 0) && (best >= 0))
    {
        c->target = best;
        c->shot = value;
    }

    recordLaterTarget(battlefield, first, best, *c);
    c->score = value;
    c->range = best < 0 ? UINT8_MAX : range;
}

void rateWeapon(Battlefield & battlefield, Dice dice, Unit & unit, Choices & c, int bank)
{
    if (weapon_bank::value(unit.uses, bank) != 0)
    {
        c.scanned = -1;
        const WeaponProfile profile = weaponProfile(unit, bank);

        for (int j = profile.first; j < profile.end; j++)
        {
            if (weaponDisabled(unit, j))
            {
                continue;
            }

            const Weapon * weapon = unitWeapon(unit, j);

            if (weapon == nullptr)
            {
                break;
            }

            if ((c.move == noScore) || !weaponReaches(*weapon, c.range))
            {
                selectTarget(battlefield, dice, unit, *weapon, j, &c);

                if (c.scanned < 0)
                {
                    break;
                }
            }

            c.total += c.score;
        }
    }
}

Assessment chooseAction(Battlefield & battlefield, Unit & unit, Choices & c, int fireAction)
{
    Assessment result = {.target = c.scanned, .weaponsRated = true, .laterTarget = c.laterTarget};

    if (c.move == noScore)
    {
        if (unit.movement == 0)
        {
            result.holds = true;
            return result;
        }

        for (int i = 0; i < battlefield.count; i++)
        {
            if (enemy(battlefield, unit, battlefield.units.at(i)))
            {
                closeRating(battlefield, unit, i, &c);
            }
        }

        result.rating.action = c.close > 0 ? closeCombatOrder : repositionOrder;
        result.total = result.rating.score = c.close > 0 ? c.close : defaultScore;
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
        c.move = defaultScore;
    }

    if (c.move > c.total)
    {
        c.total = c.move;
        result.rating = {.action = repositionOrder, .score = c.move};
        result.target = c.approach;
    }

    if (c.close > c.total)
    {
        result.rating = {.action = closeCombatOrder, .score = c.close};
        result.target = c.contact;
    }

    result.total = result.rating.score;
    return result;
}

} // namespace

Assessment assessUnit(Battlefield & battlefield, Dice dice, Unit & unit)
{
    if (((unit.flags & (unit_flag::noOrders | unit_flag::embarked)) != 0U) || ((unit.movement == 0) && (unit.uses == 0)))
    {
        return {};
    }

    /* The detachment's total includes parked aircraft, but no individual rating is installed
       until the plane enters play. */
    if (unit.isDestroyed() && (unit.position.y == -2))
    {
        return {.total = maximumRating};
    }

    Choices c;
    int action = fireOrder;

    for (int bank = 0; bank < 4; bank++)
    {
        rateWeapon(battlefield, dice, unit, c, bank);

        if (c.target < 0)
        {
            action++;
        }
    }

    return chooseAction(battlefield, unit, c, action);
}

namespace
{

int rateUnit(BattleGame & game, Unit & unit)
{
    Battlefield & battlefield = game.battlefield;
    const Assessment result = assessUnit(battlefield, Dice{game.rng}, unit);
    battlefield.ratingOf(unit) = result.rating;
    unit.target = result.target;

    if (result.holds)
    {
        unit.flags |= unit_flag::noOrders;
    }

    if (result.weaponsRated)
    {
        battlefield.battle->bank = 0;
    }

    battlefield.battle->laterTarget = result.laterTarget.value_or(battlefield.battle->laterTarget);
    return result.total;
}

void widenApproach(const Position & edge, Position & position, int & attempts)
{
    if (attempts > retryLimit)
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
Unit * launchAircraft(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;

    for (Unit & unit : battlefield.allUnits())
    {
        if ((unit.side != battlefield.turn) || unit.detached || ((unit.unitType->flags & unit_type_flag::strikeCraft) == 0U) ||
            !unit.isDestroyed() || ((unit.flags & unit_flag::noOrders) != 0U) || (unit.uses == 0) ||
            ((battlefield.armies.at(unit.side).detachmentFlags.at(unit.detachment) & detachment_flag::spent) != 0U))
        {
            continue;
        }

        const Position edge = armyEdge(battlefield, unit.side);
        Position position = boundaryCell(battlefield, edge);
        int attempts = 0;

        for (int trial = 0; trial < positionTrials * edgeTrials; trial++)
        {
            const char * site = edge.x == board::wildcard ? "launch_aircraft:1" : "launch_aircraft:2";
            const int axis = 10 + (Dice{game.rng}.roll(site) % 50);

            if (edge.x == board::wildcard)
            {
                position.x = axis;
            }
            else
            {
                position.y = axis;
            }

            if (placementCost(battlefield, unit, position.x, position.y, true) < placement_rules::blockedCost)
            {
                position.facing = board::standing(hostile(battlefield, unit.side, 0) ? board::west : 2);
                unit.flags &= ~unit_flag::destroyed;
                unit.position = position;
                unit.route = Route{.goal = position};
                unit.recallFrame = 0;
                battlefield.viewOf(unit).returning = {};
                unit.altitude = board::cruiseAltitude;
                updateLinesOfSight(battlefield, unit);
                return &unit;
            }

            widenApproach(edge, position, attempts);

            attempts++;
        }

        break;
    }

    return nullptr;
}

/* The return pose and the logical facing are independent. */
void recall(Battlefield & battlefield)
{
    Unit * unit = battlefield.battle->sortie;

    if (unit == nullptr)
    {
        return;
    }

    if (!unit->detached)
    {
        unit->flags |= unit_flag::noOrders | unit_flag::destroyed;
        unit->recallFrame = board::standing(hostile(battlefield, unit->side, 0) ? 2 : board::west);
        constexpr int eastEdge = 2'240;
        const int x = unit->position.x * board::tilePixels;
        const int edge = board::heading(unit->recallFrame) == board::west ? 0 : eastEdge;
        const int distance = abs(x - edge);
        battlefield.viewOf(*unit).returning = {
            .x = x,
            .ground = groundY(battlefield.map, unit->position),
            .distance = distance,
            .remaining = distance,
            .delay = 1,
        };
        unit->position.x = 0;
        unit->position.y = -2;
        unit->route = Route{.goal = unit->position};
    }

    battlefield.battle->sortie = nullptr;
}

bool endStrike(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;

    if (battle.priorSelection < 0)
    {
        return false;
    }

    recall(battlefield);
    battlefield.selected = std::exchange(battle.priorSelection, -1);
    const Unit & unit = battlefield.units.at(battlefield.selected);
    battle.noSelection = unit.detached;

    if (!unit.detached)
    {
        battle.bank = weapon_bank::selection(unit.uses);
        aimSelected(game);
    }

    game.events(battle_event::StrikeEnded{.unitIndex = battlefield.selected});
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
    give(game, battle_command::Hold{.unitIndex = game.battlefield.unitIndex(unit)});
}

void recall(BattleGame & game)
{
    give(game, battle_command::RecallAircraft{});
}

bool move(BattleGame & game, const Unit & unit, Position goal)
{
    return submit(game, battle_command::Move{.unitIndex = game.battlefield.unitIndex(unit), .goal = goal}).has_value();
}

void objectiveGoal(Battlefield & battlefield, Unit & unit)
{
    const Region * region = battleRegion(battlefield);
    int best = initialDistance;
    bool contested = false;

    for (int i = static_cast<int>(region->objectiveCount) - 1; i >= 0; i--)
    {
        const Position goal = {
            .x = static_cast<int32_t>(region->objectives.at(i).front()),
            .y = static_cast<int32_t>(region->objectives.at(i).at(1)),
            .facing = 0,
        };
        const bool friendly =
            battlefield.objectiveOwner.at(i) == battlefield.armies.at(unit.side).faction - faction_id::imperial;

        if ((contested || friendly) && (staggeredDistance(unit.position, goal) >= best))
        {
            continue;
        }

        const int cost = routeCost(battlefield, unit, goal.x, goal.y, false);

        if ((cost == 0) || ((contested || friendly) && (cost - 1 >= best)))
        {
            continue;
        }

        best = cost - 1;
        contested |= !friendly;
        unit.route.goal = goal;
    }
}

/* The pruning thresholds precede the progress bonus. Adjacent allies consume one of the
   same three slots as the spacing bonus. */
int scoreTile(Battlefield & battlefield, const Unit & unit, Position position, int radius, int minimum, int threshold)
{
    const Map & map = battlefield.map;
    const int idx = cellIndex(map, position.x, position.y);
    int score =
        -defaultScore * abs(binary::masked(battlefield.search.influence.at(idx), influenceMask) - battlefield.search.pressure);
    /* The incumbent score selects the search mode. Two friendly objectives can drive pressure
       to -100, so a movement scan can hit the deployment sentinel on the next candidate. */
    const bool deployment = threshold == -1000;

    if (deployment)
    {
        const Position edge = armyEdge(battlefield, unit.side);
        const int inward = 21 - abs((edge.x == 35 ? position.y : position.x) - 35);
        score = inward > 0 ? inward * placement_rules::inwardWeight : 0;
    }

    score += terrainScore(map.cells.at(idx));

    if (score + terrainMargin < threshold)
    {
        return -rejectedScore;
    }

    score += spacingScore(battlefield, unit, position, outOfAction) +
             objectiveScore(battlefield, unit.side, position, OwnObjectives::CountLess);

    if (deployment && (score < deploymentThreshold))
    {
        return score;
    }

    if (score + visibilityMargin < threshold)
    {
        return -rejectedScore;
    }

    const int area = tileSight(map, position.x, position.y, radius, minimum, battlefield.search.influence.data());

    if (area != 0)
    {
        int visible = 0;

        for (int i = 0; i < map.width * map.height; i++)
        {
            visible += battlefield.search.influence.at(i) >> visibilityShift;
        }

        score += (board::percent * visible / area) +
                 threatInLineOfSight(battlefield, unit.side, battlefield.search.influence.data());
    }

    return score;
}

void rankMove(BattleGame & game, Unit & unit)
{
    Battlefield & battlefield = game.battlefield;

    if (unit.target >= 0)
    {
        targetSight(battlefield.map, unit, battlefield.units.at(unit.target).position, battlefield.search.influence.data());
        seekCover(battlefield, unit);
    }
    else
    {
        objectiveGoal(battlefield, unit);
    }

    int radius{};
    int minimum{};
    weaponBounds(unit, &radius, &minimum);
    Position best = unit.position;
    const Position goal = unit.route.goal;
    const int remaining = staggeredDistance(best, goal);
    int high = scoreTile(battlefield, unit, best, radius, minimum, -initialScore);
    findRoute(battlefield, unit, best.x, best.y, true, false);

    for (int y = -map_limits::rowBias; y < battlefield.map.height - map_limits::rowBias; y++)
    {
        for (int x = 0; x < battlefield.map.width; x++)
        {
            const Position position = {.x = x, .y = y, .facing = 0};
            const int cost = battlefield.search.routeCosts.at(cellIndex(battlefield.map, position.x, position.y));

            if ((cost <= 1) || (cost > unit.movement + 1))
            {
                continue;
            }

            pauseSearch(game);
            int score = scoreTile(battlefield, unit, position, radius, minimum, high);

            if (remaining != 0)
            {
                score += (remaining - staggeredDistance(position, goal)) * approachWeight;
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

    if (!sameTile(best, unit.position))
    {
        std::ignore = move(game, unit, best);
    }
    else if (!submit(game, battle_command::DigIn{.unitIndex = battlefield.unitIndex(unit)}))
    {
        hold(game, unit);
    }
}

void rateDetachment(BattleGame & game, Battlefield & battlefield, int detachment, Unit *& best, int & total)
{
    for (Unit & unit : battlefield.allUnits())
    {
        if ((unit.side != battlefield.turn) || (unit.detachment != detachment) || unit.detached)
        {
            continue;
        }

        pauseSearch(game);
        findRoute(battlefield, unit, unit.position.x, unit.position.y, true, true);

        /* Restoring projected detachment mates to their live anchors drops the previous step's
           reservation bit. */
        for (Unit & mate : battlefield.allUnits())
        {
            if ((&mate == &unit) || !sameDetachment(unit, mate))
            {
                continue;
            }

            if (!sameTile(mate.position, mate.route.goal))
            {
                mate.reserved = false;
                mate.stripped = false;
            }
        }

        total += rateUnit(game, unit);

        if (battlefield.ratingOf(unit).score > ((best != nullptr) ? battlefield.ratingOf(*best).score : 0))
        {
            best = &unit;
        }
    }
}

void executeOrder(BattleGame & game, Battlefield & battlefield, Battle & battle, Unit & best)
{
    if ((battle.sortie != nullptr) && (battle.sortie->uses == 0))
    {
        recall(game);
        return;
    }

    best.route.count = 0;

    if ((battle.lastUnitIndex == battlefield.selected) && (best.uses == battle.lastUses) &&
        (best.movement == battle.lastMovement))
    {
        hold(game, best);
        recall(game);
        return;
    }

    battle.lastUnitIndex = battlefield.selected;
    battle.lastUses = best.uses;
    battle.lastMovement = best.movement;

    if (&best == battle.sortie)
    {
        rateUnit(game, best);
    }
    else
    {
        recall(game);
    }

    const int action = battlefield.ratingOf(best).action;

    if ((action == repositionOrder) && (&best == battle.sortie))
    {
        if (best.target < 0)
        {
            recall(game);
            return;
        }

        targetSight(battlefield.map, best, battlefield.units.at(best.target).position, battlefield.search.influence.data());
        seekCover(battlefield, best);
        const Position goal = best.route.goal;

        if (sameTile(goal, best.position) || !move(game, best, goal))
        {
            recall(game);
        }
    }
    else if (action == repositionOrder)
    {
        rankMove(game, best);
    }
    else if ((action == closeCombatOrder) && (best.target >= 0))
    {
        give(game, battle_command::Charge{.unitIndex = battlefield.unitIndex(best), .target = best.target});
    }
    else if ((action >= fireOrder) && (action < fireOrder + 4) && (best.target >= 0))
    {
        const battle_command::Fire fire = {
            .unitIndex = battlefield.unitIndex(best),
            .bank = action - fireOrder,
            .target = best.target,
        };

        if (!submit(game, fire))
        {
            hold(game, best);
        }
    }
    else
    {
        hold(game, best);
    }
}

// Sequential turns choose the cheapest unlocked detachment, shared turns
// the most expensive. A tie keeps the first detachment in list order.
int chooseDetachment(const Battlefield & battlefield, bool shared)
{
    const auto & cards = battlefield.armies.at(battlefield.turn).cards;
    const auto & flags = battlefield.armies.at(battlefield.turn).detachmentFlags;
    int detachment = -1;
    int price = shared ? 0 : INT_MAX;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        const auto * card = cards.at(i);

        if ((card == nullptr) || ((flags.at(i) & skipDetachment) != 0U) ||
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

void aiOrder(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    battlefield.moveInFormation = false;

    /* Check for opposition before every order. A reaction shot can exhaust the AI's
       points during its own turn. */
    if ((battlefield.review != 0) || !isContested(battlefield))
    {
        give(game, battle_command::EndTurn{});
        return;
    }

    /* Finishing an order restores the default pointer. An early unopposed return leaves the
       outgoing map pointer intact. */
    game.events(battle_event::AiDecides{});

    if ((battle->sortie != nullptr) && battle->sortie->detached)
    {
        battle->sortie = nullptr;
    }

    enemySight(battlefield, battlefield.turn, battlefield.search.influence.data());
    battlefield.search.pressure = threatPressure(battlefield, battlefield.turn, battlefield.search.influence.data());
    const bool shared = game.sharedTurn != 0;
    const bool committed = shared && (battlefield.actionMode == 1);
    const int detachment =
        committed ? battlefield.units.at(battlefield.selected).detachment : chooseDetachment(battlefield, shared);

    if (detachment < 0)
    {
        recall(game);
        give(game, battle_command::EndTurn{});
        return;
    }

    Unit * best = nullptr;
    int total = 0;

    rateDetachment(game, battlefield, detachment, best, total);

    if ((total <= 0) && !committed)
    {
        give(game, battle_command::FinishDetachment{.detachment = detachment});
        return;
    }

    if (best == nullptr)
    {
        if (battle->sortie == nullptr)
        {
            give(game, battle_command::CallAircraft{});
        }

        best = battle->sortie;

        if (best == nullptr)
        {
            give(game, battle_command::EndTurn{});
            return;
        }
    }

    battlefield.selected = battlefield.unitIndex(*best);
    battle->noSelection = false;

    executeOrder(game, battlefield, *battle, *best);
}
