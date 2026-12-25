#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>
#include <vector>

namespace combat_rules
{

constexpr int lossThreshold = 25;
constexpr int maximumPenalty = 50;
constexpr unsigned weaponTrait = 0x100U;
constexpr unsigned traitShift = 9U;
constexpr unsigned traitMask = 7U;
constexpr unsigned armoured = 0x8000U;
constexpr unsigned closeCombatTrait = 0x10000U;
constexpr unsigned specialTrait = 8U;
constexpr int invalidScore = 1000;
constexpr int weightLimit = 10;
constexpr int rankBonus = 15;
constexpr int rangeScale = 5;
constexpr int chargeRange = 7;
constexpr int chargeChoices = 5;
constexpr int chargeThreshold = 39;
constexpr unsigned effectMask = 0x4000000fU;
constexpr int burstEffect = 0x4000000b;
constexpr int titan = 7;
constexpr int specialEffect = 0x4000000c;
constexpr unsigned effectFlag = 0x40000000U;
constexpr int fallbackGun = 1011;
constexpr int baseChance = 25;
constexpr unsigned singleShot = 0x4000U;
constexpr unsigned moraleSupport = 0x20000000U;
constexpr int allyRadius = 10;
constexpr int allyBonus = 50;
constexpr int suppressionRange = 75;
constexpr unsigned moraleTrait = 0x20000U;
constexpr unsigned retreating = 0x10U;
constexpr int vehicle = 5;
constexpr int heavyVehicle = 6;
constexpr int lastRearHeading = 5;
constexpr int armourBase = 75;
constexpr int armourSpread = 51;
constexpr unsigned fieldBit = 8U;
constexpr int fieldUnit = 3120;
constexpr int specialGun = 1026;
constexpr int mountCount = 6;
constexpr unsigned shieldMask = 0x8400U;
constexpr unsigned driveDisabled = 0x8000U;
constexpr int channels = 8;
constexpr unsigned damagedDrive = 0x4000U;
constexpr int leakCycles = 100;
constexpr int smokeSpread = 9;
constexpr int smokeBias = 5;
constexpr unsigned criticalTable = 0x100U;
constexpr unsigned thirdBankUsed = 0x10000000U;
constexpr unsigned moveOrFire = 0x10000U;
constexpr unsigned fireAndMove = 0x20000U;
constexpr int slopeHeight = 8;
constexpr int altitudeScale = 64;
constexpr int viewColumns = 120;
constexpr int viewRows = 112;
constexpr int missedBeam = 899;
constexpr int missileRise = 24;
constexpr int vortexDelayMs = 80;
constexpr int barragePauseMs = 10000;
constexpr int barrageShots = 7;
constexpr int shadowDepth = -6;
constexpr int hitSpacingMs = 200;
constexpr int outerCells = 24;
constexpr int bottomMargin = 9;
constexpr int burstLimit = 10;
constexpr int firstDelayMs = 100;
constexpr int beamSpacingMs = 320;
constexpr int beamEffect = 0x4000000d;
constexpr int shotSpacingMs = 100;
constexpr unsigned pulseMask = 0x8000000f;
constexpr unsigned pulseEffect = 0x80000000;
constexpr unsigned classMask = 0xe0000000U;
constexpr int indirectClass = 0x20000000;
constexpr unsigned minimumRange = 0x20U;
constexpr int trailLimit = 32;
constexpr int beamLength = 8;
constexpr unsigned antiAir = 0x10U;
constexpr int shortRange = 5;
constexpr unsigned groupFire = 0x40U;
constexpr int pauseMs = 750;
constexpr unsigned acted = 0x800000U;
constexpr unsigned specialClass = 0x80000000U;
constexpr unsigned unavailable = 0x300010U;
constexpr int burstSlots = 32;
constexpr int flashOffset = 10;
constexpr int infantryKind = 0x30;
constexpr int smokeCycles = 20;
constexpr int defeatScore = 10;
constexpr unsigned inCloseCombat = 0x40000U;
constexpr int contactDelayMs = 330;
constexpr int impactHeight = 8;
constexpr int pushStep = 15;
constexpr int cellBytes = 6;
constexpr int collapsePage = 999;
constexpr int collapseStages = 7;
constexpr int blockedTerrain = 5;
constexpr int openTerrain = 6;
constexpr unsigned sideMask = 0xf000000U;
constexpr int holeSuffixBytes = 5;
constexpr int powerScale = 10;
constexpr int damageThreshold = 9;
constexpr int outerRoll = 5;
constexpr int blastLimit = 6;
constexpr int areaScale = 10;
constexpr int redirectHeight = 10;
constexpr int redirectDelayMs = 100;
constexpr int redirectSpread = 11;
constexpr int impactTries = 7;
constexpr int shortSpan = 40;
constexpr int smokeLimit = 64;
constexpr int effectFrames = 5;
constexpr int lastSmokeFrame = 11;
constexpr int impactDelayMs = 200;
constexpr int penetrationFactor = 15;
constexpr int penetrationScale = 10;

} // namespace combat_rules

/* Losses include the low update bit, even in the percentage calculation. */
int16_t chargeLoss(int16_t losses, const Unit * unit, int mode)
{
    int price = unit->unitType->price;
    const int hits = binary::signExtend(unit->unitType->limit);

    if ((mode == 2) || ((mode == 3) && ((unit->flags & unit_flag::shielded) != 0U)))
    {
        price = (hits != 0) ? price / (2 * hits) : 0;
    }

    if (mode == 3)
    {
        price /= 3;
    }

    if ((mode != 0) && (mode != 2) && (mode != 3))
    {
        price = 0;
    }

    // The saved loss counter wraps at 16 bits, including its update flag.
    const unsigned total = (static_cast<unsigned>(losses) & ~1U) + static_cast<unsigned>(price);
    return static_cast<int16_t>(total | 1U);
}

int lossPercent(int losses, int baseline)
{
    return (baseline != 0) ? losses * board::percent / baseline : 0;
}

int lossPenalty(int percent)
{
    if (percent <= combat_rules::lossThreshold)
    {
        return 0;
    }

    return percent >= board::percent ? combat_rules::maximumPenalty : (percent - combat_rules::lossThreshold) * 2 / 3;
}

namespace
{

int survivors(const Unit * unit)
{
    int n = 0;

    for (int i = 0; i < board::squadMembers; i++)
    {
        n += static_cast<int>(unit->rolls.at(i) != 0);
    }

    return n;
}

} // namespace

CloseCombatScore closeCombatRating(const Unit * unit)
{
    const UnitType * unitType = unit->unitType;
    CloseCombatScore a = {.score = unitType->closeAssaultFactor};

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        a.score += survivors(unit) - ((unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry ? 4 : 2);
    }

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if (((unit->flags & unit_flag::shielded) != 0U) && ((unit->disabled_slots & binary::bit(i)) != 0U))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            continue;
        }

        if ((weapon->flags & combat_rules::weaponTrait) != 0U)
        {
            a.score++;
        }

        a.traits |= (weapon->flags >> combat_rules::traitShift) & combat_rules::traitMask;
    }

    if ((unitType->flags & combat_rules::armoured) != 0U)
    {
        a.traits |= 1U;
    }

    if ((unitType->flags & combat_rules::closeCombatTrait) != 0U)
    {
        a.traits |= combat_rules::specialTrait;
    }

    return a;
}

/* Estimates never roll. Resolve the pair of base dice before either trait die, then apply
   each opponent's prior engagements. */
void resolveCloseCombat(const Unit * left, const Unit * right, Random * rng, std::array<CloseCombatScore, 2> & result)
{
    result.front() = closeCombatRating(left);
    result.at(1) = closeCombatRating(right);

    if (rng != nullptr)
    {
        result.front().score += battleDrawAt(rng, "assault_strength:1") % board::dieSides;
        result.at(1).score += battleDrawAt(rng, "assault_strength:2") % board::dieSides;
    }

    for (int i = 0; i < 2; i++)
    {
        if ((result.at(i).traits & 1U) != 0U)
        {
            result.at(i).score +=
                (rng != nullptr)
                    ? 1 + (battleDrawAt(rng, (i != 0) ? "assault_strength:4" : "assault_strength:3") % board::dieSides)
                    : 3;
        }
    }

    for (int i = 0; i < 2; i++)
    {
        for (int j = ((i != 0) ? left : right)->engagements; j > 0; j--)
        {
            result.at(i).score +=
                (rng != nullptr)
                    ? 1 + (battleDrawAt(rng, (i != 0) ? "assault_strength:6" : "assault_strength:5") % board::dieSides)
                    : 3 + binary::parity(j);
        }
    }
}

int closeCombatValue(const Unit * left, const Unit * right)
{
    static constexpr std::array<int, 11> gain = {{0, 2, 8, 16, 27, 41, 58, 72, 83, 91, 97}};

    if (((right->flags & unit_flag::aircraft) != 0U) && (right->altitude > board::elevationStep))
    {
        return -combat_rules::invalidScore;
    }

    std::array<CloseCombatScore, 2> pair{};
    resolveCloseCombat(left, right, nullptr, pair);
    const int weight = pair.front().score + 5 - pair.at(1).score;

    if (weight < 0)
    {
        return 0;
    }

    if (weight > combat_rules::weightLimit)
    {
        return board::percent * right->unitType->price;
    }

    return (right->unitType->price * gain.at(weight)) - (left->unitType->price * gain.at(combat_rules::weightLimit - weight));
}

int coverValue(const Cell * cell)
{
    /* Four index bits reach the adjacent descending-level table. */
    static constexpr std::array<int, 16> cover = {{0, 10, 0, 10, 0, 0, 20, 0, 102, 85, 68, 51, 34, 17, 9, 6}};
    return cover.at(binary::masked(cell->flags, board::setMask));
}

bool weaponReaches(const Weapon * weapon, int distance)
{
    constexpr unsigned limitedRange = 0x20U;
    constexpr int fixedRangeWeapon = 1052;
    constexpr int fixedMinimum = 12;
    const int nearLimit = weapon->key == fixedRangeWeapon ? fixedMinimum : weapon->range / 4;
    const int minimum = (weapon->flags & limitedRange) == 0U ? 0 : nearLimit;
    return (distance >= minimum) && std::cmp_less_equal(distance, weapon->range);
}

namespace
{

int separation(const Unit * attacker, const Unit * target)
{
    return staggeredDistance(attacker->position.x, attacker->position.y, target->position.x, target->position.y);
}

int relativeHeading(const Unit * attacker, const Unit * target)
{
    if (attacker == nullptr)
    {
        return 0;
    }

    const int heading = board::heading(unitFrame(target));
    const int direction =
        tileDirection(target->position.x, target->position.y, attacker->position.x, attacker->position.y, heading);
    return binary::masked((direction - heading), board::directionMask);
}

int protection(const UnitType * unitType, int row, int heading)
{
    const int frontOrSide = (heading < 2) || (heading == board::directions - 1) ? 2 : 3;
    const int column = heading == 4 ? 4 : frontOrSide;
    return static_cast<int8_t>(unitType->armour.at(row).at(column));
}

int averageArmour(const Unit * attacker, const Unit * target)
{
    const int heading = relativeHeading(attacker, target);
    int total = 0;
    int n = 0;

    for (; n < 4; n++)
    {
        const int rating = protection(target->unitType, n, heading);

        if (rating == 0)
        {
            break;
        }

        total += rating;
    }

    return (n != 0) ? total / n : 0;
}

} // namespace

int hitChance(const Session * session, const Unit * attacker, const Unit * target, int slot)
{
    const Weapon * weapon = unitWeapon(attacker, slot);
    const Cell * cell = mapCell(&session->map, target->position.x, target->position.y);

    if ((weapon == nullptr) || (cell == nullptr))
    {
        return 0;
    }

    const int penalty = ((weapon->flags & 0x8000000U) != 0U) ? 0 : coverValue(cell) + (target->covered ? 20 : 0);
    /* Truncate cover, formation skill and range separately to preserve hit chances. */
    int chance = (board::percent - penalty) * attacker->unitType->second.at(slot) / board::percent;
    chance = (board::percent +
              (combat_rules::rankBonus * (detachmentExperience(session, attacker->side, attacker->detachment) - 1))) *
             chance / board::percent;

    if (weapon->range != 0U)
    {
        chance =
            ((combat_rules::rangeScale * weapon->range) - (2 * separation(attacker, target))) * chance / (4 * weapon->range);
    }

    return chance;
}

/* The tower draws power from nearby allies on each evaluation. Zero charge deliberately
   enters the second bracket. Preview suppresses the sparks, but equipped allies and
   overload still consume draws. */
namespace
{

int towerPreview(Game * game, const Unit * unit, Weapon * preview)
{
    const Session * session = &game->session;
    int charge = 0;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * ally = &session->units.at(i);

        if ((session->faction.at(ally->side) != session->faction.at(unit->side)) || ((ally->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        const int distance = separation(ally, unit);

        if ((distance == 0) || (distance >= combat_rules::chargeRange))
        {
            continue;
        }

        if ((ally->flags & unit_flag::squad) != 0U)
        {
            charge += 2;
        }
        else if ((ally->flags & unit_flag::shielded) != 0U)
        {
            charge++;
        }
        else if ((ally->flags & unit_flag::titan) != 0U)
        {
            charge += 1 + (battleDrawAt(&game->rng, "special_parameters:1") % combat_rules::chargeChoices);
        }
    }

    if ((charge > combat_rules::chargeThreshold) &&
        (battleDrawAt(&game->rng, "special_parameters:3") % combat_rules::chargeChoices == 0))
    {
        return 0;
    }

    constexpr int tierWidth = 10;
    constexpr int peakTier = 5;
    constexpr int penetrationStep = 20;
    constexpr int maxCharge = peakTier * tierWidth;
    constexpr int highMultiplier = 6;
    constexpr int peakMultiplier = 8;
    const int scale = charge == 0 ? 2 : std::min(peakTier, 1 + ((charge - 1) / tierWidth));
    preview->penetration = static_cast<int8_t>(penetrationStep * (scale + 1));
    int multiplier = scale;

    if (scale == peakTier)
    {
        multiplier = charge <= maxCharge ? highMultiplier : peakMultiplier;
    }

    preview->multiplier = static_cast<int8_t>(multiplier);
    return unit->unitType->second.front() / peakTier * scale;
}

} // namespace

int targetValue(Game * game, const Unit * attacker, const Unit * target, int slot)
{
    const Session * session = &game->session;
    const Weapon * weapon = unitWeapon(attacker, slot);

    if (weapon == nullptr)
    {
        return 0;
    }

    /* Lifting a squad removes all its members, so do not divide by the survivor count or apply
       the ordinary penetration test. */
    if ((weapon->flags & combat_rules::effectMask) == combat_rules::burstEffect)
    {
        const int kind = unit_type_flag::kind(target->unitType->flags);
        constexpr int thirdShare = 33;
        constexpr int halfShare = 50;
        const int share = (kind == 4) || (kind == 6) ? thirdShare : halfShare;
        return target->unitType->price * (kind == combat_rules::titan ? 0 : share);
    }

    Weapon preview{};
    int chance{};

    if ((weapon->flags & combat_rules::effectMask) == combat_rules::specialEffect)
    {
        preview = *weapon;
        chance = towerPreview(game, attacker, &preview);
        weapon = &preview;
    }
    else if (((weapon->flags & combat_rules::effectFlag) == 0U) && (weapon->key == combat_rules::fallbackGun))
    {
        if ((target->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry)
        {
            return 0;
        }

        chance = combat_rules::baseChance;
    }
    else
    {
        chance = hitChance(session, attacker, target, slot);
    }

    int value = target->unitType->price * (chance > board::percent ? board::percent : chance);
    const int armour = averageArmour(attacker, target);
    const int upper = armour * 14 / 10;
    const int lower = armour * 6 / 10;

    if (upper > weapon->penetration)
    {
        if (lower > weapon->penetration)
        {
            return 0;
        }

        const int percent = (weapon->penetration - lower) * 100 / (upper + 1 - lower);
        value = value * percent / board::percent;
    }

    if ((target->flags & unit_flag::shielded) != 0U)
    {
        const int left = target->capacity - target->shields_down + target->unitType->limit - target->damage;

        if (left > 1)
        {
            value /= left;
        }
    }

    if ((target->flags & unit_flag::squad) != 0U)
    {
        const int live = survivors(target);
        value = (live != 0) ? value / live * weapon->multiplier : 0;
    }

    return value;
}

namespace
{

int roll(Game * game, const char * site)
{
    return battleDrawAt(&game->rng, site);
}

} // namespace

int detachmentExperience(const Session * session, int side, int detachment)
{
    return (side == session->owner) && (session->force_count != 0) ? session->roster.at(side).experience.at(detachment) : 1;
}

namespace
{

bool applySuppression(Game * game, int side, int detachment, Session * session, int16_t * loss, int percent, bool & first)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit->side != side) || (unit->detachment != detachment) || unit->detached)
        {
            continue;
        }

        if (first && ((unit->unitType->flags & combat_rules::singleShot) != 0U))
        {
            *loss = 0;
            return true;
        }

        first = false;
        int adjusted = percent;

        if (percent > combat_rules::lossThreshold)
        {
            for (int j = 0; j < session->count; j++)
            {
                const Unit * ally = &session->units.at(j);

                if ((ally->side == side) && ((ally->flags & unit_flag::inactive) == 0U) &&
                    ((ally->unitType->flags & combat_rules::moraleSupport) != 0U) && (ally->position.y >= 0) &&
                    (separation(unit, ally) <= combat_rules::allyRadius))
                {
                    adjusted -= combat_rules::allyBonus;
                    break;
                }
            }
        }

        int test = combat_rules::lossThreshold;

        if (adjusted > combat_rules::lossThreshold)
        {
            test += roll(game, "check_suppression:1") % combat_rules::suppressionRange;

            if ((unit->unitType->flags & combat_rules::moraleTrait) != 0U)
            {
                const int retry = 25 + (roll(game, "check_suppression:2") % 75);

                test = std::max(retry, test);
            }
        }

        if (test >= adjusted)
        {
            unit->flags &= ~combat_rules::retreating;
        }
        else if (binary::parity(*loss) != 0)
        {
            unit->flags |= combat_rules::retreating;
        }
    }

    return false;
}

} // namespace

void checkSuppression(Game * game, int side, int detachment)
{
    Session * session = &game->session;
    int16_t * loss = &session->losses.at(side).at(detachment);
    const int baseline = session->baseline.at(side).at(detachment);
    const int percent = lossPercent(*loss, baseline);
    bool first = true;

    if (applySuppression(game, side, detachment, session, loss, percent, first))
    {
        return;
    }

    /* Use the saved experience level even for rank-zero recruits. */
    const int recovery = baseline * (detachmentExperience(session, side, detachment) + 1) / 10;
    *loss = first || (recovery > *loss) ? 0 : static_cast<int16_t>(static_cast<unsigned>(*loss - recovery) & ~1U);
}

/* Mount and armour offsets share the same projection, including the
   separate truncations on diagonal bearings. */
namespace
{

void project(int direction, int x, int y, int * dx, int * dy)
{
    switch (direction)
    {
        case 0:
            *dx = x;
            *dy = y;
            break;

        case 1:
            *dx = (x / 2) - y;
            *dy = (y * 2 / 3) + (x / 4);
            break;

        case 2:
            *dx = -2 * y;
            *dy = x / 2;
            break;

        case 3:
            *dx = -y - (x / 2);
            *dy = (-y * 2 / 3) + (x / 4);
            break;

        case 4:
            *dx = -x;
            *dy = -y;
            break;

        case combat_rules::vehicle:
            *dx = y - (x / 2);
            *dy = (-y * 2 / 3) - (x / 4);
            break;

        case combat_rules::heavyVehicle:
            *dx = 2 * y;
            *dy = -x / 2;
            break;

        default:
            *dx = y + (x / 2);
            *dy = (y * 2 / 3) - (x / 4);
            break;
    }
}

void varyOffset(Game * game, int heading, int * x, int * y)
{
    static const std::array<const char *, 16> sites = {
        {
            "vary_offset:1",
            "vary_offset:2",
            "vary_offset:3",
            "vary_offset:4",
            "vary_offset:5",
            "vary_offset:6",
            "vary_offset:7",
            "vary_offset:8",
            "vary_offset:9",
            "vary_offset:10",
            "vary_offset:11",
            "vary_offset:12",
            "vary_offset:13",
            "vary_offset:14",
            "vary_offset:15",
            "vary_offset:16",
        },
    };

    if ((*x) == 0)
    {
        *x = 1;
    }

    if ((*y) == 0)
    {
        *y = 1;
    }

    const int n = roll(game, sites.at(size_t{2} * heading));
    const int sign = (binary::parity(roll(game, sites.at((2 * heading) + 1))) != 0) ? -1 : 1;

    if (binary::parity(heading) != 0)
    {
        *x -= n % *x;

        if (heading < 4)
        {
            *x = -*x;
        }
    }
    else if (binary::masked(heading, 2U) != 0)
    {
        *y = (*y - (n % *y)) * sign;

        if (heading == 2)
        {
            *x = -*x;
        }
    }
    else
    {
        *x = (n % *x) * sign;
    }

    if ((heading >= 3) && (heading <= combat_rules::lastRearHeading))
    {
        *y = -*y;
    }
}

int rollArmour(Game * game, const Unit * attacker, const Unit * target, int * x, int * y)
{
    const int heading = relativeHeading(attacker, target);
    const int hit = 1 + (roll(game, "roll_armor:1") % 5);
    int row = 0;

    while ((row < 3) && (hit > static_cast<int8_t>(target->unitType->armour.at(row).at(1))))
    {
        row++;
    }

    constexpr size_t armourValues = 6;
    const auto fields = std::span{target->unitType->armour.at(row)}.last(armourValues);
    Reader reader = {.p = fields.data(), .left = fields.size(), .failed = false};
    const int u = static_cast<int16_t>(word(&reader));
    const int v = static_cast<int16_t>(word(&reader));
    const int z = static_cast<int16_t>(word(&reader));
    const int facing = board::heading(unitFrame(target));
    int dx{};
    int dy{};
    project(facing, u, v, &dx, &dy);

    if (binary::masked(facing, 3U) == 2)
    {
        varyOffset(game, heading, &dy, &dx);
    }
    else
    {
        varyOffset(game, heading, &dx, &dy);
    }

    *x += dx;
    *y += dy - z;
    return (combat_rules::armourBase + (roll(game, "roll_armor:2") % combat_rules::armourSpread)) *
           protection(target->unitType, row, heading) / board::percent;
}

} // namespace

namespace impact_result
{

constexpr int deflected = -3;
constexpr int intercepted = -2;
constexpr int stopped = -1;

} // namespace impact_result

namespace
{

Position adjacent(Position position, int direction)
{
    position.y += step_y.at(binary::parity(position.x)).at(direction);
    position.x += step_x.at(direction);
    return position;
}

} // namespace

/* Each Dragster covers the four cardinal neighbors and their eight neighbors. The centers
   can be outside the playable grid. */
void rebuildFields(Session * session)
{
    Map * map = &session->map;

    for (int i = 0; i < map->width * map->height; i++)
    {
        map->cells.at(i).feature &= ~combat_rules::fieldBit;
    }

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        if ((unit->unitType->key != combat_rules::fieldUnit) || ((unit->flags & unit_flag::destroyed) != 0U))
        {
            continue;
        }

        for (int d = 0; d < board::directions; d += 2)
        {
            const Position center = adjacent(unit->position, d);

            for (int j = 0; j <= board::directions; j++)
            {
                const Position position = j == 8 ? center : adjacent(center, j);

                if (mapCell(map, position.x, position.y) != nullptr)
                {
                    map->cells.at((position.x * map->height) + position.y + map_limits::rowBias).feature |=
                        combat_rules::fieldBit;
                }
            }
        }
    }
}

namespace
{

bool coveredByField(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (cell != nullptr) && (binary::masked(cell->feature, combat_rules::fieldBit) != 0);
}

int fieldSource(const Session * session, Position position)
{
    for (int d = 0; d < board::directions; d += 2)
    {
        const Position center = adjacent(position, d);

        for (int j = 0; j < board::directions; j++)
        {
            const Position q = adjacent(center, j);

            for (int i = 0; i < session->count; i++)
            {
                const Unit * unit = &session->units.at(i);

                if (((unit->flags & unit_flag::destroyed) == 0U) && (unit->unitType->key == combat_rules::fieldUnit) &&
                    (unit->position.x == q.x) && (unit->position.y == q.y))
                {
                    return i;
                }
            }
        }
    }

    return -1;
}

} // namespace

/* The impact test and the later projectile callback each test the field. The original
   negates the draw before taking the remainder, so only zero fails, and an intact Kustom
   field is never spent. */
bool combat_effects::shieldHit(Game * game, Unit * unit, const Weapon * weapon, bool apply)
{
    if (unit->shields_down >= unit->capacity)
    {
        return false;
    }

    if (unit->unitType->shield_mode == 4)
    {
        if (roll(game, apply ? "shield_hit:1" : "shield_hit:2") == 0)
        {
            return false;
        }
    }
    else if (apply)
    {
        if (weapon->key == combat_rules::specialGun)
        {
            unit->shields_down = unit->capacity;
        }
        else
        {
            unit->shields_down++;
        }
    }

    if (apply)
    {
        int16_t * loss = &game->session.losses.at(unit->side).at(unit->detachment);
        *loss = chargeLoss(*loss, unit, 1);
        // The sheet's thousands digit selects the flash, independently of regeneration.
        constexpr int orkBank = 3;
        const int bank = ((unit->unitType->key / 1000) % 10 == orkBank) ? 1 : 0;
        game->session.battle->shields.push_back(ShieldFlash{.unitIndex = game->session.unitIndex(unit), .bank = bank});
    }

    return true;
}

namespace
{

int impact(Game * game, const Unit * attacker, Unit * target, const Weapon * weapon, int * x, int * y)
{
    if ((attacker != nullptr) && game->session.battle->fields && ((target->flags & unit_flag::titan) == 0U))
    {
        const Map * map = &game->session.map;
        Position start = attacker->position;
        const Position end = target->position;
        const int dir = tileDirection(start.x, start.y, end.x, end.y, 0);

        for (int i = 0; (i < combat_rules::mountCount) && coveredByField(map, start); i++)
        {
            start = adjacent(start, dir);
        }

        int cx = end.x;
        int cy = end.y;
        const bool indirect = (weapon->flags & 0x20000000U) != 0U;
        const bool hit = indirect ? coveredByField(map, end) : traceField(map, start.x, start.y, end.x, end.y, &cx, &cy, true);

        if (hit && ((roll(game, indirect ? "resolve_impact:1" : "resolve_impact:2") % 3) != 0))
        {
            *x = cx;
            *y = cy;
            return impact_result::deflected;
        }
    }

    const int armour = rollArmour(game, attacker, target, x, y);

    if (((target->flags & combat_rules::shieldMask) == unit_flag::shielded) &&
        combat_effects::shieldHit(game, target, weapon, false))
    {
        return impact_result::intercepted;
    }

    return armour > weapon->penetration ? impact_result::stopped : 1;
}

void damageChannel(Game & game, Unit & target, unsigned channel)
{
    target.damaged_channels |= binary::bit(channel);
    // A permanent critical has its own attached burst, independent of the
    // longer smoke plume at the original point of impact.
    game.session.battle->leaks.push_back(HullSmoke{
        .unitIndex = game.session.unitIndex(&target),
        .cycles = combat_rules::smokeCycles,
        .channel = static_cast<int>(channel),
        .bursting = true,
    });
}

void disableWeapon(Game & game, Unit & target, int mount, bool permanent, unsigned channel)
{
    if ((mount < 0) || std::cmp_greater_equal(mount, target.unitType->count))
    {
        return;
    }

    const Weapon * gun = unitWeapon(&target, mount);
    unsigned mask = binary::bit(mount);

    if ((gun != nullptr) && (gun->key == combat_rules::specialGun))
    {
        mask |= mask << 1U;
    }

    target.disabled_slots |= mask;

    if (!permanent)
    {
        return;
    }

    target.marked_slots |= mask;

    if (channel >= combat_rules::channels)
    {
        return;
    }

    damageChannel(game, target, channel);
    // Refresh the damaged channel with the next idle step, preserving
    // the time left on the current one.
    const int dir = board::heading(target.position.facing);
    const int length = target.art->frames.at(dir);

    if ((target.pose_delay.at(4) > 0) && (length > 1))
    {
        target.pose_frame.at(4) = (target.pose_frame.at(4) + 1) % length;
    }
}

bool resolveCritical(Unit * target, Game * game)
{
    int index = 1 + (roll(game, "critical_hit:2") % board::dieSides);
    index += roll(game, "critical_hit:3") % board::dieSides;
    const uint32_t entry = target->unitType->damage.at(index);
    const bool permanent = (entry & 0xff00U) != 0;
    const int mount = binary::signExtend(static_cast<uint8_t>(entry >> 16U));
    const unsigned channel = entry >> 24U;

    switch (entry & UINT8_MAX)
    {
        case 1:
            if (permanent)
            {
                target->marked_slots |= combat_rules::driveDisabled;

                if ((mount != 0) && (channel < combat_rules::channels))
                {
                    damageChannel(*game, *target, channel);
                }
            }

            target->disabled_slots |= combat_rules::driveDisabled;
            break;

        case 2:
            disableWeapon(*game, *target, mount, permanent, channel);
            break;

        case 3:
            if (permanent)
            {
                target->damage = target->unitType->limit;
                return false;
            }

            target->disabled_slots |= combat_rules::damagedDrive;
            break;

        case 4:
            break;

        default:
            if (std::cmp_greater_equal(++target->damage, target->unitType->limit))
            {
                return false;
            }
    }

    return true;
}

/* The two smoke offsets consume runtime draws, independently of the battle counter used
   for the critical table. */
bool absorbDamage(Game * game, Unit * target, int damage)
{
    if ((target->flags & unit_flag::shielded) == 0U)
    {
        return false;
    }

    target->damage += damage;

    if (std::cmp_greater_equal(target->damage, target->unitType->limit))
    {
        return false;
    }

    if (damage != 0)
    {
        Battle * battle = game->session.battle.get();
        const unsigned offset = target->unitType->damage.front();
        HullSmoke smoke = {
            .unitIndex = static_cast<int>(target - game->session.units.data()),
            .depth = static_cast<int>(offset >> binary::highByteShift),
            .cycles = combat_rules::leakCycles,
        };
        smoke.dy = static_cast<int8_t>(offset >> binary::wordBits) +
                   (drawAt(&game->rng, "critical_hit:1") % combat_rules::smokeSpread) - 4;
        /* The one-pixel offset forces a refresh of the first channel. */
        smoke.dx = static_cast<int8_t>(offset >> binary::byteBits) +
                   (drawAt(&game->rng, "critical_hit:2") % combat_rules::smokeSpread) - combat_rules::smokeBias;
        battle->leaks.push_back(smoke);
    }

    if (((target->unitType->flags & combat_rules::criticalTable) != 0U) &&
        ((roll(game, "critical_hit:1") % 3 == 0) || (damage == 0)) && !resolveCritical(target, game))
    {
        return false;
    }

    int16_t * loss = &game->session.losses.at(target->side).at(target->detachment);
    *loss = chargeLoss(*loss, target, 2);
    return true;
}

void spendWeapon(Unit * unit, int bank, bool isSnapFire)
{
    const int cost = weapon_bank::cost(bank);
    unit->flags &= ~binary::bit(static_cast<int>(binary::highByteShift) + bank);

    if (bank == 2)
    {
        unit->flags |= combat_rules::thirdBankUsed;
    }

    if (isSnapFire)
    {
        unit->snapFireShots -= cost;
        return;
    }

    const bool last = weapon_bank::value(unit->uses, bank) == 1;
    unit->uses -= cost;

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        return;
    }

    if ((bank == 2) || (last && ((unit->flags & combat_rules::moveOrFire) != 0U)))
    {
        unit->movement = 0;
    }
    else if ((unit->flags & combat_rules::fireAndMove) != 0U)
    {
        unit->movement -= unit->unitType->speed;

        unit->movement = std::max(unit->movement, 0);

        unit->flags &= ~combat_rules::fireAndMove;
    }
}

} // namespace

int screenY(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    const int tile = cell->flags >> 7U;
    return (position.y * board::tilePixels) + ((binary::parity(position.x) == 0) ? board::elevationStep : 0) -
           binary::masked(cell->flags, board::elevationMask) -
           ((tile != 0) && (tile < board::firstFlatTile) ? combat_rules::slopeHeight : 0);
}

namespace
{

bool inView(const Session * session, const Unit * unit)
{
    int x = unit->position.x * board::tilePixels;
    int y = screenY(&session->map, unit->position) - unit->altitude;

    if (((unit->flags & unit_flag::squad) != 0U) && (unit->route.active || unit->arrived))
    {
        x = unit->members.at(4).x;
        y = unit->members.at(4).y;
    }
    else if ((unit->flags & unit_flag::squad) != 0U)
    {
        int dx{};
        int dy{};
        memberOffset(unit, 4, &dx, &dy);
        x += dx;
        y += dy;
    }

    return (static_cast<unsigned>(x - (board::tilePixels * session->left)) <
            static_cast<unsigned>(viewport::width) * board::fullZoom / session->zoom) &&
           (static_cast<unsigned>(y - (board::tilePixels * session->top)) <
            static_cast<unsigned>(viewport::height) * board::fullZoom / session->zoom);
}

} // namespace

/* Use sprite pixels to test visibility, but tile coordinates for centering. A short shot
   can bring both endpoints into view. */
void followUnit(Game * game, const Unit * unit, bool pair)
{
    Session * session = &game->session;

    if ((unit->flags & binary::bit(session->owner)) == 0U)
    {
        return;
    }

    Position position = unit->position;
    position.y -= unit->altitude / combat_rules::altitudeScale;
    bool visible = inView(session, unit);

    if (pair && (unit->target >= 0))
    {
        const Unit * t = &session->units.at(unit->target);
        const Position q = t->position;
        position.y -= t->altitude / board::tilePixels;

        if ((abs(position.x - q.x) < (combat_rules::viewColumns / session->zoom) + 1) &&
            (abs(position.y - q.y) < combat_rules::viewRows / session->zoom))
        {
            visible = visible && inView(session, t);
            position.x = (position.x + q.x) / 2;
            position.y = (position.y + q.y) / 2;
        }
    }

    if (visible)
    {
        return;
    }

    centerView(session, position.x, position.y);
    boundView(session);
    /* Repaint even between consecutive pans. The next terrain pass can expose the intermediate
       backing pixels. */
    refreshBacking(game);
    session->battle->repaint = true;
}

/* A missed round continues beyond the target. Truncate the intercept before testing the
   edges in left/top/right/bottom order. */
namespace
{

void extendRay(const Map * map, int x, int y, int * tx, int * ty)
{
    const int dx = *tx - x;
    const int dy = *ty - y;
    const int right = (map->width * 32) - 1;
    const int bottom = ((map->height - (2 * map_limits::rowBias)) * 32) - 1;

    if (dx == 0)
    {
        *ty = dy > 0 ? bottom : 0;
        return;
    }

    if (dy == 0)
    {
        *tx = dx > 0 ? right : 0;
        return;
    }

    const int intercept = y - (dy * x / dx);
    const int topX = -intercept * dx / dy;
    const int rightY = (dy * right / dx) + intercept;
    const int bottomX = (bottom - intercept) * dx / dy;

    if ((dx < 0) && (intercept >= 0) && (intercept <= bottom))
    {
        *tx = 0;
        *ty = intercept;
    }
    else if ((dy < 0) && (topX >= 0) && (topX <= right))
    {
        *tx = topX;
        *ty = 0;
    }
    else if ((dx > 0) && (rightY >= 0) && (rightY <= bottom))
    {
        *tx = right;
        *ty = rightY;
    }
    else if ((dy > 0) && (bottomX >= 0) && (bottomX <= right))
    {
        *tx = bottomX;
        *ty = bottom;
    }
}

/* Consume the direction even for a zero-length scatter. */
void scatterAim(Game * game, Position * position)
{
    const Map * map = &game->session.map;

    if ((roll(game, "scatter_aim:1") % 3) == 0)
    {
        return;
    }

    const int first = roll(game, "scatter_aim:2");
    int steps = binary::masked(first + 1, static_cast<unsigned>(roll(game, "scatter_aim:3") + 3) & 3U);
    const int dir = binary::masked(roll(game, "scatter_aim:4"), 7U);

    while ((steps--) != 0)
    {
        position->y += step_y.at(binary::parity(position->x)).at(dir);
        position->x += step_x.at(dir);
    }

    position->x = std::max(position->x, 0);

    if (position->x >= map->width)
    {
        position->x = map->width - 1;
    }

    position->y = std::max(position->y, -map_limits::rowBias);

    if (position->y >= map->height - map_limits::rowBias)
    {
        position->y = map->height - map_limits::rowBias - 1;
    }
}

int missileSheet(const Battle * battle, int key)
{
    for (int i = 0; (i < missile_art::missileSheets) && (battle->missile_key.at(i) != 0); i++)
    {
        if (battle->missile_key.at(i) == key)
        {
            return i;
        }
    }

    return -1;
}

void fly(Battle * battle, Projectile * projectile, int angle, int tx, int ty, int span)
{
    projectile->dx = tx - projectile->x;
    projectile->dy = ty - projectile->y;
    const int major = abs(projectile->dx) > abs(projectile->dy) ? abs(projectile->dx) : abs(projectile->dy);
    projectile->angle = angle;
    projectile->sheet = missileSheet(battle, projectile->missed_beam ? combat_rules::missedBeam : projectile->weapon->primary);
    const int duration = projectile->sheet < 0 ? 0 : battle->missiles.at(projectile->sheet).at(angle).front().duration;
    projectile->steps = (major / Projectile::flightStep) + 1;
    projectile->remaining = projectile->delay;
    battle->pending = field_action::followContact;
    battle->delay = duration * ((span / Projectile::flightStep) + 1) / 2;
}

/* Kustom guns roll once for the volley. Each round aims at the marker again, but only a
   successful accuracy roll replaces the previous impact result. Each penetration gets its
   own callback. */
void casualty(Game * game, Unit * unit, const char * site);

void kustomVolley(Game * game, Unit * left, Unit * target, const Weapon * weapon)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const int count = 1 + (roll(game, "special_attack:1") % 10);

    if (count == 1)
    {
        if ((left->flags & unit_flag::titan) == 0U)
        {
            int x = left->position.x * board::tilePixels;
            int y = screenY(&session->map, left->position);

            if (impact(game, left, left, weapon, &x, &y) != 0)
            {
                casualty(game, left, "special_attack:1");
            }
        }

        return;
    }

    const int facing = board::heading(left->position.facing);
    const auto & mount = left->unitType->offsets.front();
    int dx{};
    int dy{};
    int result = 0;
    project(facing, mount.at(0), mount.at(1), &dx, &dy);
    const int x = left->position.x * 32;
    const int y = screenY(&session->map, left->position);

    for (int i = 0; i < count; i++)
    {
        int tx = target->position.x * board::tilePixels;
        int ty = screenY(&session->map, target->position);

        if (roll(game, "special_attack:9") % board::percent <= hitChance(session, left, target, 0))
        {
            result = impact(game, left, target, weapon, &tx, &ty);
        }

        if (result == 0)
        {
            extendRay(&session->map, x, y, &tx, &ty);
        }

        Projectile * p = &battle->shots.at(battle->shot_count++);
        *p = Projectile{
            .weapon = weapon,
            .source = session->unitIndex(left),
            .target = session->unitIndex(target),
            .hits = result,
            .cell = target->position,
            .x = x + dx,
            .y = y + dy - mount.at(2),
            .delay = (result != 0) ? combat_rules::hitSpacingMs * i : 1,
            .height = mount.at(2),
        };
        int span = abs(tx - p->x);

        span = std::max(abs(ty - p->y), span);

        fly(battle, p, facing, tx, ty, span);
    }

    /* A freestanding Kustom gun kicks back one cell. The
       projectile starts above the old cell even after occupancy moves. */
    if ((left->flags & unit_flag::titan) == 0U)
    {
        const int back = board::heading((facing + 4));
        Position dest = left->position;
        dest.y += step_y.at(binary::parity(dest.x)).at(back);
        dest.x += step_x.at(back);

        if ((static_cast<unsigned>(dest.x) < static_cast<unsigned>(session->map.width)) && (dest.y >= -map_limits::rowBias) &&
            (dest.y < session->map.height - map_limits::rowBias) && canLand(session, left, dest.x, dest.y, back))
        {
            refreshRectangle(session, left->position, dest);
            left->position = left->route.goal = dest;
            left->reserved = left->stripped = false;
        }
    }
}

/* The two rings are centered on the lifted unit but indexed by the shooter's parity. The
   last lookup survives an empty search. */
const Unit * landingVictim(Game * game, const Unit * attacker, const Unit * target)
{
    static constexpr std::array<int, 24> dx = {
        {0, 1, 2, 1, 0, -1, -2, -1, 0, 1, 2, 3, 4, 3, 2, 1, 0, -1, -2, -3, -4, -3, -2, -1},
    };
    static constexpr std::array<std::array<int, 24>, 2> dy = {
        {
            {-1, 0, 0, 1, 1, 1, 0, 0, -2, -1, -1, 0, 0, 1, 1, 2, 2, 2, 1, 1, 0, 0, -1, -1},
            {-1, -1, 0, 0, 1, 0, 0, -1, -2, -2, -1, -1, 0, 0, 1, 1, 2, 1, 1, 0, 0, -1, -1, -2},
        },
    };
    const Session * session = &game->session;
    std::array<const Unit *, combat_rules::outerCells> options{};
    const Unit * victim = nullptr;
    int count = 0;

    for (int i = 0; i < combat_rules::outerCells; i++)
    {
        victim = routeBlocker(session,
                              target,
                              target->position.x + dx.at(i),
                              target->position.y + dy.at(binary::parity(attacker->position.x)).at(i));

        if ((victim == nullptr) || ((victim->flags & unit_flag::inactive) != 0U) || (victim->detachment < 0) ||
            (session->faction.at(victim->side) == session->faction.at(attacker->side)) ||
            (protection(victim->unitType, 1, 0) > protection(target->unitType, 1, 0)))
        {
            continue;
        }

        options.at(count++) = victim;
    }

    if (count == 0)
    {
        return victim;
    }

    return options.at(count == 1 ? 0 : roll(game, "special_attack:2") % count);
}

/* Choose the destination at launch. Only the last beam transfers the drop to the victim; a
   missed beam just crosses the original cell. */
void liftAttack(Game * game, const Unit * left, Unit * t, const Weapon * weapon, int previous)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const int kind = unit_type_flag::kind((previous < 0 ? t : &session->units.at(previous))->unitType->flags);

    if ((kind == combat_rules::titan) || (t->detachment < 0))
    {
        return;
    }

    const Position start = left->position;
    const Position target = t->position;
    int count = 1;
    int collision = -1;
    int facing = board::heading(unitFrame(t));
    const bool hit = roll(game, "special_attack:7") % 6 <= ((kind == 4) || (kind == 6) ? 1 : 2);

    if (hit)
    {
        const Unit * other = landingVictim(game, left, t);
        Position dest = target;

        if ((other != nullptr) && (roll(game, "special_attack:3") % 3 == 0))
        {
            collision = session->unitIndex(other);
            dest.x = other->position.x;
            dest.y = other->position.y;
        }
        else
        {
            int steps = 1 + (roll(game, "special_attack:4") % 3);
            const int d = roll(game, "special_attack:5") % 8;

            while ((steps--) != 0)
            {
                dest.y += step_y.at(binary::parity(dest.x)).at(d);
                dest.x += step_x.at(d);
            }

            dest.x = std::max(dest.x, 0);

            if (dest.x >= session->map.width)
            {
                dest.x = session->map.width - 1;
            }

            dest.y = std::max(dest.y, 0);

            dest.y = std::min(dest.y, session->map.height - combat_rules::bottomMargin);

            if (!canLand(session, t, dest.x, dest.y, d))
            {
                dest = target;
            }
        }

        t->position = t->route.goal = dest;
        t->stripped = false;
        facing = board::heading((facing + (((roll(game, "special_attack:6") % 2) != 0) ? 1 : -1)));
        count = staggeredDistance(start.x, start.y, target.x, target.y) / 2;

        count = std::max(count, 2);

        count = std::min(count, combat_rules::burstLimit);
    }

    const int angle = tileDirection(start.x, start.y, target.x, target.y, 0);
    const auto & mount = left->unitType->offsets.front();
    int dx{};
    int dy{};
    project(board::heading(start.facing), mount.at(0), mount.at(1), &dx, &dy);
    const int x = (start.x * 32) + dx;
    const int y = screenY(&session->map, start) + dy - mount.at(2);
    const int tx = target.x * 32;
    const int ty = screenY(&session->map, target);
    const int span = abs(tx - x) > abs(ty - y) ? abs(tx - x) : abs(ty - y);

    for (int i = 0; i < count; i++)
    {
        Projectile * projectile = &battle->shots.at(battle->shot_count++);
        *projectile = Projectile{
            .weapon = weapon,
            .source = session->unitIndex(left),
            .target = session->unitIndex(t),
            .cell = target,
            .x = x,
            .y = y,
            .delay = combat_rules::firstDelayMs + (combat_rules::beamSpacingMs * i),
            .height = mount.at(2),
            .collision = collision,
            .landing_facing = facing,
            .missed_beam = !hit,
            .first_beam = hit && (i == 0),
            .lift = hit && (i == count - 1),
        };
        fly(battle, projectile, angle, tx, ty, span);
    }
}

void extendProjectile(Position * cell, const Session * session, Battle * battle, Projectile * projectile)
{
    int endX = projectile->x + projectile->dx;
    int endY = projectile->y + projectile->dy;
    const int span = abs(projectile->dx) > abs(projectile->dy) ? abs(projectile->dx) : abs(projectile->dy);

    if (projectile->clipped)
    {
        extendRay(&session->map, projectile->x, projectile->y, &endX, &endY);
    }

    fly(battle, projectile, projectile->angle, endX, endY, span);
    projectile->steps =
        ((abs(projectile->dx) > abs(projectile->dy) ? abs(projectile->dx) : abs(projectile->dy)) / Projectile::pulseStep) + 1;
    battle->pending = field_action::focusCell;
    battle->delay = battle->missiles.at(projectile->sheet).at(projectile->angle).front().duration *
                    ((span / Projectile::pulseStep) + 1) / 2;
    battle->area_focus = projectile->cell;

    if (cell != nullptr)
    {
        *cell = projectile->cell;
    }
}

void multiplyShots(const Unit * left, const Weapon * weapon, int & shots, bool multi)
{
    if (multi)
    {
        shots *= weapon->multiplier;

        if (((left->flags & unit_flag::squad) != 0U) && (survivors(left) < shots))
        {
            shots = survivors(left);
        }
    }
}

void accumulateHits(Projectile * projectile, int result)
{
    if (projectile->hits <= 0)
    {
        projectile->hits = result;
    }
    else if (result > 0)
    {
        projectile->hits++;
    }
}

void resolveDirectShots(Game * game,
                        const Unit * left,
                        Unit * t,
                        int slot,
                        Projectile * projectile,
                        int shots,
                        int & tx,
                        int & ty)
{
    const auto * session = &game->session;
    const Weapon * weapon = projectile->weapon;
    /* The initial aim follows the leader sprite. Only a penetrating
       hit replaces that point with the center of the target tile. */
    ty -= t->altitude;

    if ((t->flags & unit_flag::squad) != 0U)
    {
        int ox{};
        int oy{};
        memberOffset(t, 4, &ox, &oy);
        tx += ox;
        ty += oy;
    }

    const int kind = unit_type_flag::kind(t->unitType->flags);
    const bool multi = (kind == 1) || (kind == 3) || (kind == 8);

    multiplyShots(left, weapon, shots, multi);

    const int chance = hitChance(session, left, t, slot);

    while ((shots-- > 0) && (multi || (projectile->hits <= 0)))
    {
        if (roll(game, projectile->hits > 0 ? "raw_attack_target:3" : "raw_attack_target:2") % board::percent > chance)
        {
            continue;
        }

        const int result = impact(game, left, t, weapon, &tx, &ty);

        accumulateHits(projectile, result);
    }

    if (projectile->hits == impact_result::deflected)
    {
        projectile->redirected = true;
        projectile->cell = Position{.x = tx, .y = ty, .facing = 0};
        tx *= board::tilePixels;
        ty = screenY(&session->map, projectile->cell);
    }
    else if (projectile->hits > 0)
    {
        tx = t->position.x * board::tilePixels;
        ty = screenY(&session->map, t->position);
    }
}

void projectVolley(const Session * session,
                   const Unit * left,
                   int slot,
                   Projectile * projectile,
                   int tx,
                   int ty,
                   Position * cell)
{
    Battle * battle = session->battle.get();
    const Weapon * weapon = projectile->weapon;
    /* Fire from the displayed anchor. Unlike the impact marker, a plane above a flat tile set
       has no slope bias. */
    int x = left->position.x * board::tilePixels;
    int y = (((left->flags & unit_flag::aircraft) != 0U) ? groundY(&session->map, left->position)
                                                         : screenY(&session->map, left->position)) -
            left->altitude;

    if ((left->flags & unit_flag::squad) != 0U)
    {
        int dx{};
        int dy{};
        memberOffset(left, 4, &dx, &dy);
        x += dx;
        y += dy;
    }

    int dx = abs(tx - x) / 2;
    int dy = abs(ty - y);
    const auto angle = [=]
    {
        constexpr int west = 6;

        if (dy > 2 * dx)
        {
            return ty < y ? 0 : 4;
        }

        if (dx > 2 * dy)
        {
            return tx < x ? west : 2;
        }

        if (ty < y)
        {
            return tx < x ? west + 1 : 1;
        }

        return tx < x ? west - 1 : 3;
    }();
    const auto & mount = left->unitType->offsets.at(slot);
    project(board::heading(left->position.facing), mount.at(0), mount.at(1), &dx, &dy);
    projectile->x = x + dx;
    projectile->y = y + dy - mount.at(2);
    projectile->height = binary::signExtend(mount.at(2));
    int span = abs(tx - projectile->x);

    span = std::max(abs(ty - projectile->y), span);

    if ((projectile->hits == 0) && (projectile->area == 0) && ((weapon->flags & combat_rules::minimumRange) == 0U))
    {
        extendRay(&session->map, projectile->x, projectile->y, &tx, &ty);
    }

    fly(battle, projectile, angle, tx, ty, span);

    if (projectile->redirected)
    {
        projectile->target = fieldSource(session, projectile->cell);
    }

    if (cell != nullptr)
    {
        *cell = projectile->cell;
        battle->pending = field_action::focusCell;
    }
}

Missile missileKind(const Weapon & weapon)
{
    switch (weapon.flags & combat_rules::pulseMask)
    {
        case combat_rules::specialClass | 1U:
            return Missile::Barrage;

        case combat_rules::specialClass | 2U:
            return Missile::Warp;

        case combat_rules::specialClass | 4U:
            return Missile::Vortex;

        default:
            return Missile::None;
    }
}

void launchMissile(Game & game, const Unit & unit, Projectile & shot)
{
    auto & session = game.session;
    auto & battle = *session.battle;
    const bool vortex = shot.missile == Missile::Vortex;
    const auto from = unit.position;

    if (vortex)
    {
        combat_effects::scatterVortex(game, shot);
    }
    else
    {
        // Warp uses the Barrage hop count as the last critical hit's severity.
        shot.payload = 3 + (roll(&game, "launch_special:2") % 4);
    }

    const auto end = shot.cell;
    const int angle = tileDirection(from.x, from.y, end.x, end.y, 0);
    const auto & mount = unit.unitType->offsets.at((vortex || ((unit.flags & unit_flag::titan) != 0U)) ? 2 : 0);
    int dx = 0;
    int dy = 0;
    project(angle, mount.front(), mount.at(1), &dx, &dy);
    shot.height = binary::signExtend(mount.at(2));
    shot.endHeight = vortex ? board::elevationStep : shot.height + combat_rules::missileRise;
    shot.x = (from.x * board::tilePixels) + dx;
    shot.y = screenY(&session.map, from) + dy - shot.height;
    shot.delay = vortex ? combat_rules::vortexDelayMs : 1;
    int x = (end.x * board::tilePixels) + static_cast<int>(vortex && (from.x == end.x));
    int y = screenY(&session.map, end);
    const int span = std::max(abs(x - shot.x), abs(y - shot.y));

    if (shot.clipped)
    {
        extendRay(&session.map, shot.x, shot.y, &x, &y);
    }

    const int pending = battle.pending;
    const int delay = battle.delay;
    fly(&battle, &shot, angle, x, y, span);
    battle.area_focus = end;
    battle.pending = field_action::focusCell;

    if (vortex && (span <= combat_rules::shortSpan))
    {
        battle.pending = pending;
        battle.delay = delay;
    }
}

} // namespace

/* A ground salvo has no unit target. Each mount inherits the preceding
   mount's scattered cell, but the bank tests range against the original. */
void combat_effects::launch(Game * game, Unit * left, Unit * t, int slot, int previous, Position * cell)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();
    const Weapon * weapon = unitWeapon(left, slot);

    if ((weapon->flags & combat_rules::effectMask) == combat_rules::burstEffect)
    {
        liftAttack(game, left, t, weapon, previous);
        return;
    }

    if (((weapon->flags & combat_rules::effectMask) == combat_rules::beamEffect) && (t != nullptr))
    {
        kustomVolley(game, left, t, weapon);
        return;
    }

    Projectile * projectile = &battle->shots.at(battle->shot_count++);
    *projectile = Projectile{
        .weapon = weapon,
        .source = session->unitIndex(left),
        .target = (t != nullptr) ? session->unitIndex(t) : -1,
        .cell = (cell != nullptr) ? *cell : t->position,
        .delay = (battle->shot_count - battle->volley_start) * combat_rules::shotSpacingMs,
    };

    projectile->missile = missileKind(*weapon);

    if (projectile->missile != Missile::None)
    {
        launchMissile(*game, *left, *projectile);
        return;
    }

    if ((weapon->flags & combat_rules::pulseMask) == combat_rules::pulseEffect)
    {
        launchPulsa(game, left, projectile);

        if (!projectile->pulsa)
        {
            battle->shot_count--;
            return;
        }

        extendProjectile(cell, session, battle, projectile);

        return;
    }

    int tx = projectile->cell.x * board::tilePixels;
    int ty = screenY(&session->map, projectile->cell);
    const int shots = ((left->flags & unit_flag::titan) != 0U) ? left->quantity.at(slot) : left->unitType->first.at(slot);

    if ((weapon->flags & combat_rules::classMask) == combat_rules::indirectClass)
    {
        projectile->area = shots * weapon->multiplier;

        if (!lineOfSight(&session->map,
                         left->position.x,
                         left->position.y,
                         left->altitude / board::elevationStep,
                         projectile->cell.x,
                         projectile->cell.y,
                         (t != nullptr) ? t->altitude / board::elevationStep : 0))
        {
            scatterAim(game, &projectile->cell);
            tx = projectile->cell.x * board::tilePixels;
            ty = screenY(&session->map, projectile->cell);
        }

        projectile->redirected = battle->fields && ((left->flags & unit_flag::titan) == 0U) &&
                                 coveredByField(&session->map, projectile->cell) && ((roll(game, "intercept_cell:1") % 3) != 0);
    }
    else
    {
        resolveDirectShots(game, left, t, slot, projectile, shots, tx, ty);
    }

    projectVolley(session, left, slot, projectile, tx, ty, cell);
}

/* A miss can still be visible beyond the target when contact ends.
   Keep its sprite independent of the next gunner's attack. */
void releaseMisses(Battle * battle)
{
    int active = 0;

    for (int i = 0; i < battle->shot_count; i++)
    {
        const Projectile projectile = battle->shots.at(i);

        if ((projectile.hits != 0) || (projectile.area != 0) || projectile.lift || projectile.pulsa ||
            (projectile.missile != Missile::None))
        {
            battle->shots.at(active++) = projectile;
        }
        else if (battle->trail_count < combat_rules::trailLimit)
        {
            battle->trails.at(battle->trail_count++) = projectile;
        }
    }

    battle->shot_count = active;
}

namespace
{

void recoil(Unit * unit, int bank)
{
    if (bank >= 3)
    {
        return;
    }

    const auto & pose = unit->art->recoil.at(bank).at(board::heading(unit->position.facing));

    if (pose.front().count == 0)
    {
        return;
    }

    unit->recoil_time = 0;
    int length = 0;

    while ((length < combat_rules::beamLength) && (pose.at(length).count != 0))
    {
        unit->recoil_time += pose.at(length++).duration;
    }

    if (unit->recoil_time <= 0)
    {
        return;
    }

    unit->recoil_pending = true;
    constexpr int recoilBit = 5;
    unit->recoil = static_cast<int>(binary::bit(recoilBit + bank));

    if ((unit->flags & unit_flag::squad) == 0U)
    {
        unit->pose_delay.at(4) = -unit->recoil_time;
    }
    else
    {
        for (int i = 0; i < board::squadMembers; i++)
        {
            unit->pose_delay.at(i) = -unit->recoil_time - (length * unit->rolls.at(i));
        }

        unit->recoil_time += length * unit->rolls.at(4);
    }
}

/* Anti-air mounts share a running distance. Each halves the distance inherited by later
   mounts, even on a miss. */
bool mountReaches(const Weapon * weapon, const Unit * unit, int * range)
{
    if ((unit->unitType->flags & combat_rules::singleShot) != 0U)
    {
        if ((weapon->flags & combat_rules::antiAir) != 0U)
        {
            *range /= 2;
        }
        else if (*range > combat_rules::shortRange)
        {
            return false;
        }
    }

    return weaponReaches(weapon, *range);
}

} // namespace

namespace
{

void countShots(const Unit * left, const WeaponProfile & profile, int & needed)
{
    for (int i = profile.first; i < profile.end; i++)
    {
        const Weapon * weapon = unitWeapon(left, i);
        const unsigned effect = (weapon != nullptr) ? weapon->flags & 0x4000000fU : 0;
        needed += (effect == combat_rules::beamEffect) || (effect == combat_rules::burstEffect) ? combat_rules::burstLimit : 1;
    }
}

void observeVolley(const Game * game, bool isSnapFire, const Unit * left, const Session * session, Battle * battle)
{
    battle->volley_start = battle->shot_count;

    if ((game->observeAttack != nullptr) && (isSnapFire || (!session->hotseat && (left->side != session->owner))))
    {
        game->observeAttack(isSnapFire ? "reserve_fire:1" : "computer_order:1", std::to_underlying(left->id), left->uses);
    }
}

void spendDetachmentUses(const Unit * left, Session * session, const Weapon & weapon)
{
    if ((weapon.flags & combat_rules::groupFire) == 0U)
    {
        return;
    }

    for (int j = 0; j < session->count; j++)
    {
        Unit * other = &session->units.at(j);

        if ((other->side == left->side) && (other->detachment == left->detachment) && !other->detached)
        {
            other->uses = 0;
        }
    }
}

} // namespace

bool fireBank(Game * game, Unit * left, Unit * t, int bank, bool isSnapFire)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if ((t->flags & unit_flag::inactive) != 0U)
    {
        return false;
    }

    /* A trailing blast can release contact while a later salvo is still
       in flight. Keep its impacts live, but restart the launch delays
       and camera tracking for the reacting gunner. */
    if ((battle->pending == field_action::idle) || isSnapFire)
    {
        releaseMisses(battle);
    }

    const WeaponProfile profile = weaponProfile(left, &bank);
    int needed = 0;

    countShots(left, profile, needed);

    if (battle->shot_count + needed > static_cast<int>(sizeof battle->shots / sizeof *battle->shots.data()))
    {
        return false;
    }

    observeVolley(game, isSnapFire, left, session, battle);

    int range = separation(left, t);
    const Weapon * fired = nullptr;
    const int previous = isSnapFire ? session->unitIndex(t) : left->target;
    left->target = session->unitIndex(t);

    for (int i = profile.first; i < profile.end; i++)
    {
        const Weapon * w = unitWeapon(left, i);

        if ((w == nullptr) || ((left->disabled_slots & binary::bit(i)) != 0U) || !mountReaches(w, t, &range))
        {
            continue;
        }

        if (fired == nullptr)
        {
            fired = w;
            const int dir = tileDirection(
                left->position.x, left->position.y, t->position.x, t->position.y, board::heading(left->position.facing));

            if (isSnapFire)
            {
                retainFootprint(session, left, dir);
            }

            const bool rotate = dir != board::heading(unitFrame(left));
            left->position.facing = board::standing(dir);
            followUnit(game, left, true);

            // Turning in place projects the squad only on a new bearing.
            // Snap Fire and hidden computer orders reposition it directly.
            if (rotate || isSnapFire || (session->turn != session->owner))
            {
                left->arrived = false;
                scatterSquadMembers(left, &game->rng);
            }

            spendWeapon(left, bank, isSnapFire);
        }

        spendDetachmentUses(left, session, *w);
        combat_effects::launch(game, left, t, i, previous, nullptr);
    }

    if (fired == nullptr)
    {
        return false;
    }

    weaponSound(game, fired, false);

    if (battle->shot_count == battle->volley_start)
    {
        battle->pending = field_action::pause;
        battle->delay = combat_rules::pauseMs;
    }

    recoil(left, bank);

    if (!isSnapFire)
    {
        weaponProfile(left, &battle->bank);
    }

    left->flags |= combat_rules::acted;
    battle->reacting = isSnapFire;

    if (session->turn == session->owner)
    {
        battle->combat_hover = true;
    }

    session->action_mode = 1;
    return true;
}

namespace
{

bool inRange(const Session * session, const Unit * attacker, const Unit * target, WeaponProfile profile)
{
    if ((profile.end < 0) || ((target->flags & unit_flag::inactive) != 0U) ||
        (session->faction.at(attacker->side) == session->faction.at(target->side)))
    {
        return false;
    }

    int d = separation(attacker, target);

    if ((target->unitType->flags & combat_rules::singleShot) != 0U)
    {
        if (profile.anti_air)
        {
            d /= 2;
        }
        else if (d > combat_rules::shortRange)
        {
            return false;
        }
    }

    if ((d == 0) || (d < profile.minimum) || (d > profile.maximum))
    {
        return false;
    }

    return (profile.indirect && ((target->flags & binary::bit(attacker->side)) != 0U)) ||
           lineOfSight(&session->map,
                       attacker->position.x,
                       attacker->position.y,
                       attacker->altitude / board::elevationStep,
                       target->position.x,
                       target->position.y,
                       target->altitude / board::elevationStep);
}

} // namespace

/* Initial selection retains the last eligible foe. Cycling instead
   stops at the first eligible successor, wrapping to the current foe. */
void chooseTarget(Session * session, Unit * unit, bool cycle)
{
    const WeaponProfile profile = weaponProfile(unit, &session->battle->bank);

    if ((unit->target >= 0) && inRange(session, unit, &session->units.at(unit->target), profile))
    {
        if (!cycle)
        {
            return;
        }

        for (int j = 1; j < session->count; j++)
        {
            const int i = (unit->target + j) % session->count;

            if (inRange(session, unit, &session->units.at(i), profile))
            {
                unit->target = i;
                return;
            }
        }

        return;
    }

    unit->target = -1;

    for (int i = 0; i < session->count; i++)
    {
        if (inRange(session, unit, &session->units.at(i), profile))
        {
            unit->target = i;
        }
    }
}

namespace
{

bool canFireAtCell(const Weapon & weapon)
{
    // Cell-capable launchers (Pulsa) are not ordinary area weapons.
    return ((weapon.flags & combat_rules::classMask) == combat_rules::indirectClass) ||
           ((weapon.flags & combat_rules::pulseMask) == combat_rules::pulseEffect);
}

bool fireAtCell(Game * game,
                Position cell,
                Session * session,
                Battle * battle,
                Unit * left,
                int bank,
                const WeaponProfile & profile)
{
    const int distance = staggeredDistance(left->position.x, left->position.y, cell.x, cell.y);
    int count = 0;

    for (int i = profile.first; i < profile.end; i++)
    {
        if ((left->disabled_slots & binary::bit(i)) != 0U)
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(left, i);

        if (weapon == nullptr)
        {
            break;
        }

        if (!weaponReaches(weapon, distance))
        {
            continue;
        }

        if (!canFireAtCell(*weapon))
        {
            return true;
        }

        count++;
    }

    if (count == 0)
    {
        return true;
    }

    releaseMisses(battle);

    if (battle->shot_count + count > static_cast<int>(sizeof battle->shots / sizeof *battle->shots.data()))
    {
        return true;
    }

    followUnit(game, left, true);

    for (int i = 0; i < session->count; i++)
    {
        session->units.at(i).undo.valid = false;
    }

    battle->area_focus = cell;
    battle->combat_hover = true;

    if (!left->route.turning)
    {
        battle->panel_direction = board::heading(unitFrame(left));
    }

    const int direction = tileDirection(left->position.x, left->position.y, cell.x, cell.y, board::heading(unitFrame(left)));

    if (((left->flags & unit_flag::squad) == 0U) && turnUnit(left, direction, false))
    {
        battle->pending = static_cast<int>(weapon_bank::mask(bank));
        battle->turn_pending = battle->cell_order = true;
        return true;
    }

    battle->volley_start = battle->shot_count;
    spendWeapon(left, bank, false);
    const Weapon * first = nullptr;

    for (int i = profile.first; i < profile.end; i++)
    {
        if ((left->disabled_slots & binary::bit(i)) != 0U)
        {
            continue;
        }

        const Weapon * w = unitWeapon(left, i);

        if (w == nullptr)
        {
            break;
        }

        if (weaponReaches(w, distance))
        {
            if (first == nullptr)
            {
                first = w;
            }

            spendDetachmentUses(left, session, *w);
            combat_effects::launch(game, left, nullptr, i, -1, &battle->area_focus);
        }
    }

    weaponSound(game, first, false);

    return false;
}

} // namespace

/* A cell order turns before spending the first eligible mount. The camera follows the
   gunner and later the scattered impact point. */
void fireCell(Game * game, Position cell)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    battle->cell_order = false;

    if ((battle->pending != 0) || battle->no_selection || (session->review != 0) || (session->turn != session->owner) ||
        (mapCell(&session->map, cell.x, cell.y) == nullptr))
    {
        return;
    }

    Unit * left = &session->units.at(session->selected);
    int bank = battle->bank;
    const WeaponProfile profile = weaponProfile(left, &bank);

    if (!profile.indirect || (bank != battle->bank) || (left->side != session->owner))
    {
        return;
    }

    if (fireAtCell(game, cell, session, battle, left, bank, profile))
    {
        return;
    }

    left->flags |= combat_rules::acted;
    session->action_mode = 1;

    recoil(left, bank);
    weaponProfile(left, &battle->bank);
}

void fireSelected(Game * game, const char * site)
{
    Session * session = &game->session;
    Unit * left = &session->units.at(session->selected);

    if ((left->side != session->owner) || (session->turn != session->owner) || (session->review != 0) ||
        (session->battle->pending != 0))
    {
        return;
    }

    if ((left->uses != 0) || (left->target < 0) || ((session->units.at(left->target).flags & unit_flag::destroyed) != 0U))
    {
        chooseTarget(session, left, false);
    }

    if (game->observeAttack != nullptr)
    {
        game->observeAttack(site, std::to_underlying(left->id), left->uses);
    }

    if ((left->target < 0) || (left->uses == 0))
    {
        session->battle->await_hover = true;
        return;
    }

    Battle * battle = session->battle.get();
    const Unit * target = &session->units.at(left->target);
    followUnit(game, left, true);

    if (!left->route.turning)
    {
        battle->panel_direction = board::heading(unitFrame(left));
    }

    const int direction = tileDirection(
        left->position.x, left->position.y, target->position.x, target->position.y, board::heading(unitFrame(left)));

    if (((left->flags & unit_flag::squad) == 0U) && turnUnit(left, direction, false))
    {
        /* A turn consumes no ammunition. The slow phase timer retries
           the attack with the same weapon bank after each octant. */
        battle->pending = static_cast<int>(weapon_bank::mask(battle->bank));
        battle->combat_hover = true;
        battle->turn_pending = true;
        return;
    }

    battle->repaint = true;

    if (fireBank(game, left, &session->units.at(left->target), session->battle->bank, false))
    {
        for (int i = 0; i < session->count; i++)
        {
            session->units.at(i).undo.valid = false;
        }
    }
}

namespace
{

void rateSnapFireBanks(const Unit * target, Game * game, Unit *& best, int & high, int & chosen, Unit * attacker, int & range)
{
    for (int bank = 0; bank < 4; bank++)
    {
        if ((bank == 2) || (weapon_bank::value(attacker->snapFireShots, bank) == 0))
        {
            continue;
        }

        int index = bank;
        const WeaponProfile profile = weaponProfile(attacker, &index);
        int value = 0;

        for (int j = profile.first; j < profile.end; j++)
        {
            const Weapon * weapon = unitWeapon(attacker, j);

            if ((weapon == nullptr) ||
                (((weapon->flags & combat_rules::classMask) == combat_rules::indirectClass) && (target->altitude > 1)) ||
                (((weapon->flags & combat_rules::specialClass) != 0U) && (target->altitude != 0)))
            {
                continue;
            }

            if (mountReaches(weapon, target, &range))
            {
                value += targetValue(game, attacker, target, j);
            }
        }

        if ((value > high) || ((value == high) && (index > chosen)))
        {
            best = attacker;
            chosen = index;
            high = value;
        }
    }
}

} // namespace

bool snapFire(Game * game, Unit * target)
{
    if (((target->flags & combat_rules::unavailable) != 0U) || ((target->flags & combat_rules::acted) == 0U))
    {
        return false;
    }

    target->flags &= ~combat_rules::acted;
    Session * session = &game->session;
    Unit * best = nullptr;
    int high = 0;
    int chosen = 4;

    for (int i = 0; i < session->count; i++)
    {
        Unit * attacker = &session->units.at(i);

        if ((session->faction.at(attacker->side) == session->faction.at(target->side)) || (attacker->snapFireShots == 0) ||
            ((attacker->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        if (!lineOfSight(&session->map,
                         target->position.x,
                         target->position.y,
                         target->altitude / board::elevationStep,
                         attacker->position.x,
                         attacker->position.y,
                         attacker->altitude / board::elevationStep))
        {
            continue;
        }

        int range = separation(attacker, target);

        rateSnapFireBanks(target, game, best, high, chosen, attacker, range);
    }

    if ((best == nullptr) || !fireBank(game, best, target, chosen, true))
    {
        return false;
    }

    /* A reaction interrupts movement before the usual route-completion
       callback. The player can no longer roll the move back. */
    if (session->turn == session->owner)
    {
        for (int i = 0; i < session->count; i++)
        {
            session->units.at(i).undo.valid = false;
        }

        session->battle->marker_time = marker_state::markerAbsent;
    }

    return true;
}

namespace
{

constexpr int casualtyDelayMs = 500;

void beginCasualty(Game * game, Unit * target)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    stopMotionSound(game, target);

    if (!battle->no_selection && (target == &session->units.at(session->selected)))
    {
        battle->pending = field_action::complete;
        battle->delay = casualtyDelayMs;
    }
}

void combatFieldLoss(Session & session, const Unit & target)
{
    // The deflection footprint disappears immediately, while the detached
    // field plays its final sequence at the wreck.
    rebuildFields(&session);
    session.battle->shields.push_back(ShieldFlash{.unitIndex = session.unitIndex(&target), .bank = ShieldFlash::dragster});
}

void loseUnit(Game * game, Unit * target, bool armed, int16_t * loss)
{
    constexpr int fieldGenerator = 3120;
    constexpr unsigned emptyDetachment = 0x40U;
    constexpr unsigned noWreck = 0x80000U;
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    int * points = (target->side != 0) ? &session->enemy_points : &session->points;
    *points = *points > target->unitType->price ? *points - target->unitType->price : 0;
    *loss = chargeLoss(*loss, target, 0);
    target->flags |= unit_flag::destroyed;
    target->detached = true;

    if (target->unitType->key == fieldGenerator)
    {
        combatFieldLoss(*session, *target);
    }

    target->route = Route{};
    target->target = -1;
    target->undo.valid = false;
    bool empty = session->vacancies.at(target->side).at(target->detachment) == 0U;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * other = &session->units.at(i);

        if ((other->side == target->side) && (other->detachment == target->detachment) && !other->detached)
        {
            empty = false;
        }
    }

    if (empty)
    {
        session->detachmentFlags.at(target->side).at(target->detachment) |= emptyDetachment;
        checkPlayer(session, target->side);
    }

    if (armed && ((target->unitType->flags & noWreck) == 0U))
    {
        markWreck(&session->map, target->unitType, target->position, unitFrame(target));
    }

    /* The overview marks change immediately, but the backing pixels wait for a pan. */
    const bool dirty = battle->terrain_dirty;
    refreshRectangle(session, target->position, target->position);
    battle->terrain_dirty = dirty;
}

int loseMember(Game * game, Unit * target, bool armed)
{
    beginCasualty(game, target);
    Session * session = &game->session;
    int16_t * loss = &session->losses.at(target->side).at(target->detachment);
    int member = 4;
    const int children = survivors(target) - 1;

    if (((target->flags & unit_flag::squad) != 0U) && (children > 0))
    {
        *loss = chargeLoss(*loss, target, 3);
        int rank = roll(game, "remove_figure:1") % children;

        for (int i = 0; i < 4; i++)
        {
            if ((target->rolls.at(i) != 0U) && ((rank--) == 0))
            {
                member = i;
                break;
            }
        }
    }
    else
    {
        loseUnit(game, target, armed, loss);
    }

    return member;
}

void showCasualty(Game * game, Unit * target, int member)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();
    lossSound(game, target);
    const int turn = roll(game, member == 4 ? "raw_casualty:1" : "remove_figure:2") % 3;
    int dx = 0;
    int dy = 0;

    if ((target->flags & unit_flag::squad) != 0U)
    {
        memberOffset(target, member, &dx, &dy);
        target->rolls.at(member) = 0;

        /* A reused child sprite stays hidden until reload. A falling leader, by contrast, becomes
           visible immediately. */
        if ((member == 4) || ((target->flags & binary::bit(session->owner)) != 0U))
        {
            target->fallen.at(member) = battle->fallen_count + 1;
        }
    }

    Fallen * item = &battle->fallen.at(battle->fallen_count++);
    item->in_squad = (target->flags & unit_flag::squad) != 0;
    item->key = target->unitType->key;
    item->cell = target->position;

    /* Record the actual sprite position. A completed walk can stop a few pixels short of the
       projected formation. */
    if (item->in_squad && target->arrived)
    {
        item->x = target->members.at(member).x;
        item->y = target->members.at(member).y;
    }
    else
    {
        item->x = (target->position.x * board::tilePixels) + dx;
        item->y = groundY(&session->map, target->position) + dy;
    }

    const int frame = unitFrame(target);
    constexpr unsigned coverBit = 0x1000U;
    constexpr unsigned fallingPose = 0x400U;
    constexpr unsigned instantLossKind = 0x30U;
    const bool covered = member == 4 ? binary::masked(frame, coverBit) != 0 : target->child_cover;
    const auto direction = static_cast<unsigned>(board::heading(frame + turn - 1));
    item->frame = static_cast<int>(fallingPose | (covered ? coverBit : 0U) | direction);

    if ((target->flags & unit_flag::aircraft) != 0U)
    {
        combat_effects::beginCrash(*game, *target, *item);
        return;
    }

    /* Record infantry immediately. Vehicles enter the persisted list only after their 500 ms
       pose ends. */
    if (item->in_squad || ((target->unitType->flags & unit_type_flag::kindMask) == instantLossKind))
    {
        battle->loss_order.at(battle->recorded_count++) = battle->fallen_count - 1;
    }
    else
    {
        item->falling_ms = casualtyDelayMs;
    }

    if (!item->in_squad && (target->art->channels > 1))
    {
        item->blast_owner = 1 + session->unitIndex(target);
    }
}

Unit * passenger(Session * session, const Unit * transport, int passengerOrder)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit->transportId == transport->id) && (unit->passengerOrder == passengerOrder))
        {
            unit->transportId.reset();
            unit->passengerOrder = unit->transfer_action = 0;
            return unit;
        }
    }

    return nullptr;
}

void removePassengers(Game * game, Unit * target)
{
    // Process passengers in boarding order before the transport's
    // falling pose. An embarked casualty has no visible debris.
    struct Manifest
    {
        Unit * transport;
        int passengerOrder;
        int member;
    };
    std::vector<Manifest> pending{{.transport = target, .passengerOrder = 1, .member = 0}};

    while (!pending.empty())
    {
        auto & frame = pending.back();

        if (std::cmp_greater(frame.passengerOrder, frame.transport->unitType->category))
        {
            if (frame.transport != target)
            {
                frame.transport->rolls.at(frame.member) = 0;
            }

            pending.pop_back();
            continue;
        }

        Unit * current = passenger(&game->session, frame.transport, frame.passengerOrder++);

        if (current == nullptr)
        {
            continue;
        }

        while ((current->flags & unit_flag::destroyed) == 0U)
        {
            const int member = loseMember(game, current, false);

            if (((current->flags & unit_flag::destroyed) != 0U) &&
                ((current->unitType->flags & unit_type_flag::transport) != 0U))
            {
                pending.push_back({.transport = current, .passengerOrder = 1, .member = member});
                break;
            }

            current->rolls.at(member) = 0;
        }
    }
}

void removeMember(Game * game, Unit * target, bool armed)
{
    if ((target->flags & unit_flag::destroyed) != 0U)
    {
        return;
    }

    const int member = loseMember(game, target, armed);

    if (((target->flags & unit_flag::destroyed) != 0U) && ((target->unitType->flags & unit_type_flag::transport) != 0U))
    {
        removePassengers(game, target);
    }

    if (armed)
    {
        showCasualty(game, target, member);
    }
    else
    {
        target->rolls.at(member) = 0;
    }
}

/* Event 7 belongs to the first falling frame. Resolve all missile, splash and crater rolls
   for the tick before advancing the falling unit. */
void startBlasts(Game * game, Fallen * item)
{
    Battle * battle = game->session.battle.get();
    const Unit * unit = &game->session.units.at(item->blast_owner - 1);
    const UnitArt * art = unit->art;
    const Pose * pose = &art->idle.at(art->start.at(board::heading(unitFrame(unit))) + unit->pose_frame.at(4));
    item->blast_owner = 0;

    for (int i = 1; i < art->channels; i++)
    {
        const Sprite * part = &pose->layers.at(i);
        const int delay = 100 + (drawAt(&game->rng, "death_event:1") % 200);

        if (battle->secondary_count == combat_rules::burstSlots)
        {
            continue;
        }

        battle->secondary.at(battle->secondary_count++) = Blast{
            .x = item->x + part->dx,
            .y = item->y + part->dy - combat_rules::flashOffset,
            .frame = -1,
            .remaining = delay,
        };
    }
}

void casualty(Game * game, Unit * unit, const char * site)
{
    if (game->observeAttack != nullptr)
    {
        game->observeAttack(site, std::to_underlying(unit->id), unit->uses);
    }

    removeMember(game, unit, true);
}

void collapseHits(Game * game, const Structure * structure);

void impactLoss(Game * game, Unit * unit, const char * site)
{
    Battle * battle = game->session.battle.get();
    const int before = battle->fallen_count;
    casualty(game, unit, site);

    if ((battle->fallen_count > before) && ((unit->flags & (unit_flag::squad | unit_flag::aircraft)) == 0U) &&
        ((unit->unitType->flags & unit_type_flag::kindMask) != combat_rules::infantryKind))
    {
        battle->fallen.at(before).burst.cycles = combat_rules::smokeCycles;
        battle->burning++;
    }
}

/* Hidden computer movement snaps both units into place. This scatters a squad again even
   if it already faces its target. */
bool faceOpponent(Game * game, Unit * attacker, const Unit * target)
{
    const Session * session = &game->session;
    const int d = tileDirection(attacker->position.x,
                                attacker->position.y,
                                target->position.x,
                                target->position.y,
                                board::heading(unitFrame(attacker)));

    if ((attacker->disabled_slots & combat_rules::driveDisabled) != 0U)
    {
        return false;
    }

    if (((attacker->flags & combat_rules::retreating) == 0U) &&
        (((session->turn != session->owner) && (game->options.watch_ai == 0)) ||
         ((attacker->flags & binary::bit(session->owner)) == 0U)))
    {
        attacker->position.facing = board::standing(d);
        attacker->arrived = false;
        scatterSquadMembers(attacker, &game->rng);
        return false;
    }

    return turnUnit(attacker, d, false);
}

} // namespace

/* Wait for both headings, then install two cycles of the leader's attack SET. Squad
   members have independent one-cycle poses. */
void startCloseCombat(Game * game, Unit * left)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if ((static_cast<unsigned>(left->target) >= static_cast<unsigned>(session->count)) ||
        ((session->units.at(left->target).flags & unit_flag::inactive) != 0U))
    {
        battle->pending = field_action::idle;
        return;
    }

    Unit * right = &session->units.at(left->target);
    battle->pending = field_action::turnToContact;
    left->flags &= ~combat_rules::acted;
    left->undo.valid = false;
    left->position.facing = board::withHeading(board::charging, board::heading(left->position.facing));
    // Both units must advance their turns, even if the first is still turning.
    const bool leftTurning = faceOpponent(game, left, right);
    const bool rightTurning = faceOpponent(game, right, left);

    if (leftTurning || rightTurning)
    {
        return;
    }

    battle->pending = field_action::fighting;
    battle->marker_time = marker_state::markerAbsent;
    left->position.facing = board::withHeading(board::defending, board::heading(left->position.facing));
    resolveCloseCombat(left, right, &game->rng, battle->duel);

    if (((battle->duel.front().traits & combat_rules::specialTrait) != 0U) &&
        ((right->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry) &&
        (binary::parity(roll(game, "start_assault:1")) != 0))
    {
        battle->duel.at(1).score = -combat_rules::defeatScore;
    }
    else
    {
        left->flags &= ~combat_rules::inCloseCombat;
    }

    if (battle->duel.at(1).score != -combat_rules::defeatScore)
    {
        left->movement = left->uses = 0;
    }

    battle->combatant.front() = session->unitIndex(left);
    battle->combatant.at(1) = left->target;

    for (int i = 0; i < 2; i++)
    {
        Unit * unit = &session->units.at(battle->combatant.at(i));
        constexpr int closeCombatPose = 0x100;
        unit->recoil = closeCombatPose + (unit->covered ? board::covered : 0);
        unit->recoil_time = 0;
        const auto & poses =
            unit->art->closeCombat.at(static_cast<size_t>(unit->covered)).at(board::heading(unit->position.facing));

        for (int j = 0; (j < board::directions) && (poses.at(j).count != 0); j++)
        {
            unit->recoil_time += 2 * (poses.at(j).duration + unit->rolls.at(4));
        }

        unit->recoil_pending = true;
        battle->pose_time.at(i) = unit->recoil_time;
    }
}

/* Record a single casualty observation for the entire losing squad. */
namespace
{

bool closeCombatLoss(Game * game, Unit * unit, int margin, unsigned traits)
{
    if ((traits & 2U) != 0U)
    {
        margin += (roll(game, "assault_loss:1") % board::dieSides) + 1;
    }

    if (absorbDamage(game, unit, margin) && (((traits & 4U) == 0U) || absorbDamage(game, unit, 0)))
    {
        return false;
    }

    Battle * battle = game->session.battle.get();
    const int before = battle->fallen_count;
    impactLoss(game, unit, "assault_loss:1");

    if (battle->fallen_count > before)
    {
        battle->fallen.at(before).closeCombatBurst = true;
    }

    while ((unit->flags & unit_flag::destroyed) == 0U)
    {
        removeMember(game, unit, true);
    }

    return true;
}

void finishCloseCombat(Game * game)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    Unit * left = &session->units.at(battle->combatant.front());
    Unit * target = &session->units.at(battle->combatant.at(1));
    followUnit(game, left, true);

    if (battle->duel.at(1).score != -combat_rules::defeatScore)
    {
        left->engagements++;
        left->flags |= combat_rules::inCloseCombat;
    }

    target->engagements++;
    left->target = -1;
    const int margin = battle->duel.front().score - battle->duel.at(1).score;

    if (margin < 0)
    {
        closeCombatLoss(game, left, -margin, battle->duel.at(1).traits);
    }

    if ((margin > 0) && closeCombatLoss(game, target, margin, battle->duel.front().traits))
    {
        battle->pose_time.at(1) = 0;
        battle->pending = field_action::pause;
        battle->delay = combat_rules::contactDelayMs;
    }
}

} // namespace

/* Only the attacker's callback resolves the duel. A surviving defender can finish before
   or after it. */
void advanceCloseCombat(Game * game, int elapsed)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    for (int i = 0; i < 2; i++)
    {
        if (battle->pose_time.at(i) == 0)
        {
            continue;
        }

        Unit * unit = &session->units.at(battle->combatant.at(i));

        if (unit->recoil_pending)
        {
            continue;
        }

        battle->pose_time.at(i) -= elapsed;

        if (battle->pose_time.at(i) > 0)
        {
            continue;
        }

        battle->pose_time.at(i) = 0;

        if (i == 0)
        {
            finishCloseCombat(game);
        }

        if ((unit->flags & unit_flag::destroyed) == 0U)
        {
            unit->position.facing = board::standing(board::heading(unit->position.facing));
            unit->arrived = false;
            scatterSquadMembers(unit, &game->rng);
        }
    }

    if ((battle->pose_time.front() == 0) && (battle->pose_time.at(1) == 0) && (battle->pending == field_action::fighting))
    {
        battle->pending = field_action::idle;
        battle->refresh_hint = true;
    }
}

/* The victim follows a slower path. Each squad member shares the trajectory but has a
   separate SET clock. The leader triggers landing. Scatter the squad before removing its
   children and finally its leader. */
bool advanceDrop(const Unit * unit, Projectile * projectile, int elapsed)
{
    const bool squad = (unit->flags & 0x200U) != 0U;

    for (int i = squad ? 0 : 4; i < board::squadMembers; i++)
    {
        if (squad && (unit->rolls.at(i) == 0U))
        {
            continue;
        }

        const UnitArt * art = memberArt(unit->art, i);
        const auto & poses = squad ? art->walk.at(projectile->angle) : art->drive.front().at(projectile->angle);
        projectile->drop_delay.at(i) -= elapsed;

        while ((projectile->drop_delay.at(i) <= 0) && (projectile->drop_steps.at(i) < projectile->steps))
        {
            int index = (projectile->drop_steps.at(i) != 0) ? projectile->drop_frame.at(i) + 1 : 0;

            if (std::cmp_equal(index, poses.size()) || (poses.at(index).count == 0))
            {
                index = 0;
            }

            projectile->drop_frame.at(i) = index;
            projectile->drop_steps.at(i)++;
            projectile->drop_delay.at(i) += poses.at(index).duration + unit->rolls.at(i);
        }
    }

    projectile->remaining = projectile->drop_delay.at(4);
    return projectile->remaining > 0;
}

namespace
{

bool dropVictim(Game * game, Projectile * projectile, int elapsed)
{
    Session * session = &game->session;
    Unit * unit = &session->units.at(projectile->target);

    if ((unit->flags & unit_flag::destroyed) != 0U)
    {
        return false;
    }

    const bool squad = (unit->flags & 0x200U) != 0U;

    if (!projectile->dropping)
    {
        projectile->x = projectile->cell.x * board::tilePixels;
        projectile->y = screenY(&session->map, projectile->cell);
        projectile->dx = (unit->position.x * board::tilePixels) - projectile->x;
        projectile->dy = screenY(&session->map, unit->position) - projectile->y;

        if ((projectile->dx == 0) && (projectile->dy == 0))
        {
            projectile->dx = projectile->dy = 1;
        }

        projectile->height = squad ? 0 : combat_rules::impactHeight;
        const int dx = abs(projectile->dx);
        const int dy = abs(projectile->dy);
        projectile->steps = (dx > dy ? dx : dy) / combat_rules::pushStep;
        projectile->dropping = true;

        if (!squad)
        {
            unit->position.facing = board::standing(projectile->landing_facing);
        }

        projectile->angle = squad ? board::heading(unitFrame(unit)) : projectile->landing_facing;

        for (int i = 0; i < board::squadMembers; i++)
        {
            projectile->drop_delay.at(i) = 1;
        }

        /* The new beams precede the victim in the sprite list. Its
           trajectory receives this same tick when traversal reaches it. */
    }

    if (advanceDrop(unit, projectile, elapsed))
    {
        return true;
    }

    if (squad)
    {
        scatterSquadMembers(unit, &game->rng);
        Structure * structure =
            findDamageable(&session->map, unit->position.x * board::tilePixels, screenY(&session->map, unit->position));

        if (structure != nullptr)
        {
            collapseHits(game, structure);
            session->battle->terrain_dirty |= damageObject(&session->map, structure);
        }

        while (survivors(unit) > 1)
        {
            removeMember(game, unit, true);
        }
    }

    impactLoss(game, unit, "lifta_land:1");

    if (projectile->collision >= 0)
    {
        impactLoss(game, &session->units.at(projectile->collision), "lifta_land:2");
    }

    return false;
}

} // namespace

void withdrawLoss(Game * game, Unit * unit)
{
    /* No weapon: the children are removed in random order, but there
       are no falling-pose draws, blocked cells or battle-list entries. */
    if (game->observeAttack != nullptr)
    {
        game->observeAttack("withdraw_actors:1", std::to_underlying(unit->id), unit->uses);
    }

    while ((unit->flags & unit_flag::destroyed) == 0U)
    {
        removeMember(game, unit, false);
    }
}

/* Project one cloud at each roof cell, then fill the front of the column down to ground
   level. Even a gap gets a base cloud. */
namespace
{

void placeClouds(const Session * session, const Structure * structure, Battle * battle)
{
    int left = session->map.width;
    int right = -1;
    Reader cells = structure->footprint;

    while (cells.left != 0U)
    {
        const int x = structure->x + static_cast<int16_t>(word(&cells));
        take(&cells, combat_rules::cellBytes);

        left = std::min(x, left);

        right = std::max(x, right);
    }

    left = std::max(left, 0);

    if (right >= session->map.width)
    {
        right = session->map.width - 1;
    }

    for (int x = left; x <= right; x++)
    {
        int top = session->map.height;
        int bottom = 0;
        int high = 1;
        cells = structure->footprint;

        while (cells.left != 0U)
        {
            const int col = structure->x + static_cast<int16_t>(word(&cells));
            const int y = structure->y + static_cast<int16_t>(word(&cells));
            const int height = static_cast<int16_t>(word(&cells)) / 2;
            word(&cells);

            if (col != x)
            {
                continue;
            }

            top = std::min(top, y);

            bottom = std::max(bottom, y);

            high = std::max(height, high);
        }

        const int shift = static_cast<int>((binary::parity(structure->x) == 0) && (binary::parity(x) != 0));
        const int roof = bottom >= top ? bottom - top + 1 : 0;

        for (int i = 0; i < roof + high; i++)
        {
            const int y = bottom + shift - (i < roof ? i : 0);
            const int rise = 32 * (i < roof ? high : high - 1 - (i - roof));

            if (mapCell(&session->map, x, y) == nullptr)
            {
                continue;
            }

            if (static_cast<size_t>(battle->cloud_count) == sizeof battle->clouds / sizeof *battle->clouds.data())
            {
                return;
            }

            battle->clouds.at(battle->cloud_count++) = Cloud{
                .x = x * board::tilePixels,
                .y = screenY(&session->map, Position{.x = x, .y = y, .facing = 0}) - rise,
                .height = rise,
                .action = static_cast<int>(structure->collapse_action),
            };
        }
    }
}

void collapseClouds(const Session * session, const Structure * structure)
{
    Battle * battle = session->battle.get();

    if ((structure->collapse_set != combat_rules::collapsePage) || (structure->collapse_action >= combat_rules::collapseStages))
    {
        return;
    }

    placeClouds(session, structure, battle);
}

void collapseHits(Game * game, const Structure * structure)
{
    collapseClouds(&game->session, structure);

    if ((structure->cost != combat_rules::blockedTerrain) && (structure->cost != combat_rules::openTerrain))
    {
        return;
    }

    Session * session = &game->session;
    Reader cells = structure->footprint;

    while (cells.left != 0U)
    {
        const int dx = static_cast<int16_t>(word(&cells));
        const int dy = static_cast<int16_t>(word(&cells));
        take(&cells, 4);
        const int x = structure->x + dx;
        const int y = structure->y + dy + static_cast<int>((binary::parity(structure->x) == 0) && (binary::parity(dx) != 0));

        for (int i = 0; i < session->count; i++)
        {
            Unit * unit = &session->units.at(i);

            if ((occupancyAt(unit, x, y, false, session->owner) & combat_rules::sideMask) == 0U)
            {
                continue;
            }

            /* One casualty call removes the entire squad. Only that
               call, not each individual falling pose, is journaled. */
            if (game->observeAttack != nullptr)
            {
                game->observeAttack("collapse_hits:1", std::to_underlying(unit->id), unit->uses);
            }

            while ((unit->flags & unit_flag::destroyed) == 0U)
            {
                removeMember(game, unit, true);
            }

            break;
        }
    }

    /* Even at zero effects volume, choose and request a sample. Both draws share the runtime
       RNG. */
    drawAt(&game->rng, "collapse:1");
    drawAt(&game->rng, "dispatch_sample:1");
}

/* The center can create or deepen a crater. Neighboring structures still take half power,
   in compass order. */
void damageRing(Game * game, int x, int y, int power, bool center)
{
    Session * session = &game->session;
    Map * map = &session->map;
    const Cell * cell = mapCell(map, x, y);

    if (cell == nullptr)
    {
        return;
    }

    Structure * structure = findStructure(map, x, y);

    if ((structure == nullptr) || (memcmp(&structure->name.at(1), "_HOLE", combat_rules::holeSuffixBytes) == 0))
    {
        if (center && ((structure != nullptr) ||
                       ((board::terrainKind(cell->terrain) == 0) && ((roll(game, "update_crater:1") % 4) == 0))))
        {
            const int index = (structure != nullptr) ? static_cast<int>(structure - map->objects.data()) : map->structures;

            if (updateCrater(map, x, y, structure, map->city ? 'B' : 'A'))
            {
                paintCrater(game, index);
            }
        }

        return;
    }

    if (structure->damage == 0U)
    {
        structure = findDamageable(map, x, y);
    }

    if (structure == nullptr)
    {
        return;
    }

    int score = roll(game, "damage_ring:1") % board::dieSides;
    score += (roll(game, "damage_ring:2") % board::dieSides) + structure->resistance - (power / combat_rules::powerScale);

    if (score < 2)
    {
        collapseHits(game, structure);
        session->battle->terrain_dirty |= damageObject(map, structure);
    }
    else if ((score < combat_rules::damageThreshold) && (structure->resistance != 0U))
    {
        structure->resistance--;
    }
}

} // namespace

void pulseDamage(Game * game, const Pulse * pulse)
{
    const Position center = pulse->center;
    const int power = binary::signExtend(pulse->weapon->penetration);
    damageRing(game, center.x, center.y, power, true);

    for (int i = 0; i < (pulse->radius == 2 ? combat_rules::outerCells : board::directions); i++)
    {
        const Position tile = ringCell(center, binary::parity(center.x), i);
        const bool inner = (pulse->radius == 2) && (i < 8);
        damageRing(game, tile.x, tile.y, inner ? power : power / 2, inner);
    }
}

namespace
{

void resolvePush(const Push * push, Unit * unit, Game * game, bool final, bool outer, bool titan, int & rolls)
{
    while ((rolls--) != 0)
    {
        int x = 0;
        int y = 0;
        const bool crushed = final && !outer && !titan;
        const int hit = crushed ? 1 : impact(game, nullptr, unit, push->weapon, &x, &y);

        if (hit == impact_result::intercepted)
        {
            combat_effects::shieldHit(game, unit, push->weapon, true);
        }
        else if ((hit == 1) && (crushed || !absorbDamage(game, unit, 1)))
        {
            const int before = game->session.battle->fallen_count;
            impactLoss(game, unit, crushed ? "land_push:1" : "land_push:2");

            if (((unit->flags & unit_flag::squad) == 0U) && (game->session.battle->fallen_count > before))
            {
                Fallen * loss = &game->session.battle->fallen.at(before);
                int z{};
                projectilePosition(&push->motion, push->motion.steps, &loss->x, &loss->y, &z);
                loss->frame = board::withHeading(
                    board::wreck, board::heading(loss->frame + push->heading - board::heading(unit->position.facing)));
            }

            return;
        }
    }
}

} // namespace

/* Use the two rolls saved at displacement, but resolve armour on landing. A final pulse
   destroys ordinary units outright. */
void landPush(Game * game, Unit * unit, const Push * push)
{
    const bool final = push->state == 5;
    const bool outer = final && (push->distance >= 3);
    const bool titan = final && !outer && ((unit->flags & 0x800U) != 0U);
    constexpr int titanRolls = 6;
    int rolls = titan ? titanRolls : push->state + 1;

    if (outer)
    {
        rolls = static_cast<int>(push->hit % combat_rules::outerRoll > 1);
    }

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        scatterSquadMembers(unit, &game->rng);

        if (!final && (binary::parity(push->impactRoll) == 0))
        {
            rolls = 0;
        }
        else if (!outer && (!final || ((unit->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry)))
        {
            while (survivors(unit) > 1)
            {
                removeMember(game, unit, true);
            }

            casualty(game, unit, "land_push:3");
            return;
        }
    }

    resolvePush(push, unit, game, final, outer, titan, rolls);
}

namespace
{

void areaHit(Game * game, const Projectile * projectile)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const int x = projectile->cell.x;
    const int y = projectile->cell.y;

    if (battle->blast_count < combat_rules::blastLimit)
    {
        battle->blasts.at(battle->blast_count++) =
            Blast{.x = x * board::tilePixels, .y = screenY(&session->map, projectile->cell)};
    }

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit->flags & unit_flag::inactive) != 0U)
        {
            continue;
        }

        const int d = staggeredDistance(x, y, unit->position.x, unit->position.y) + unit->altitude;

        if ((d > 1) || ((d != 0) && (binary::parity(roll(game, "area_hit:1")) == 0)))
        {
            continue;
        }

        int n = ((unit->flags & unit_flag::squad) != 0U) ? survivors(unit) : 1;
        int dx = 0;
        int dy = 0;

        while ((roll(game, "area_hit:2") % board::percent <= projectile->area * combat_rules::areaScale) && (n-- > 0))
        {
            const int result = impact(game, nullptr, unit, projectile->weapon, &dx, &dy);

            if (result == impact_result::intercepted)
            {
                combat_effects::shieldHit(game, unit, projectile->weapon, true);
                impactSound(game, true);
            }
            else if (result == impact_result::stopped)
            {
                impactSound(game, false);
            }
            else if ((result > 0) && !absorbDamage(game, unit, 1))
            {
                impactLoss(game, unit, "area_hit:1");
            }
        }
    }

    damageRing(game, x, y, projectile->weapon->penetration, true);

    for (int d = 0; d < board::directions; d++)
    {
        damageRing(game, x + step_x.at(d), y + step_y.at(binary::parity(x)).at(d), projectile->weapon->penetration / 2, false);
    }

    areaSound(game, projectile->weapon);
}

} // namespace

/* Advance the major coordinate in fixed steps. The intercept and projected coordinate each
   truncate separately. */
void projectilePosition(const Projectile * projectile, int frame, int * x, int * y, int * z)
{
    *x = projectile->x;
    *y = projectile->y;
    *z = projectile->height;

    if (frame == 0)
    {
        return;
    }

    const bool horizontal = abs(projectile->dx) >= abs(projectile->dy);
    const int major = horizontal ? projectile->dx : projectile->dy;
    const int minor = horizontal ? projectile->dy : projectile->dx;

    if (major == 0)
    {
        return;
    }

    const int start = horizontal ? projectile->x : projectile->y;
    const int end = start + major;
    constexpr int dropStep = 15;
    const int travel = projectile->pulsa ? Projectile::pulseStep : Projectile::flightStep;
    const int defaultStep = projectile->dropping ? dropStep : travel;
    const int step = projectile->travelStep != 0 ? projectile->travelStep : defaultStep;
    const int axis = start + ((major < 0 ? -step : step) * frame);
    const int other = (horizontal ? projectile->y : projectile->x) + minor + (minor * axis / major) - (minor * end / major);
    *x = horizontal ? axis : other;
    *y = horizontal ? other : axis;
    int endZ = projectile->pulsa ? board::elevationStep : board::elevationStep / 2;

    if (projectile->missile != Missile::None)
    {
        endZ = projectile->endHeight;
    }
    else if (projectile->dropping)
    {
        endZ = projectile->pulsa ? 0 : 2 * projectile->height;
    }

    const int dz = endZ - projectile->height;
    *z = endZ + (dz * axis / major) - (dz * end / major);
}

/* The redirected leg starts at the field, not at the gun. Direct fire skips the emitter
   before looking for a second field or a new victim. Area fire takes one step plus a
   separate scatter die. */
namespace
{

void redirectImpact(Game * game, Projectile * projectile, Session * session, Position & dest, bool & miss, int & x, int & y)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if (occupancyAt(unit, x, y, false, session->owner) == 0U)
        {
            continue;
        }

        projectile->target = i;
        projectile->hits = impact(game, nullptr, unit, projectile->weapon, &x, &y);
        projectile->height = combat_rules::redirectHeight;
        dest = unit->position;
        miss = false;
        break;
    }
}

void traceRedirect(Game * game,
                   const Projectile * projectile,
                   Position & origin,
                   Position & dest,
                   int dir,
                   int range,
                   int & x,
                   int & y)
{
    const Map * map = &game->session.map;
    const bool miss = range < 0;

    if (!miss && (projectile->area != 0))
    {
        int steps = 1 + (roll(game, "deflect_projectile:2") % combat_rules::redirectSpread);

        while ((steps--) != 0)
        {
            dest = adjacent(dest, dir);
        }
    }
    else if (!miss)
    {
        for (int i = 0; (i < combat_rules::impactTries) && traceField(map, origin.x, origin.y, dest.x, dest.y, &x, &y, true);
             i++)
        {
            origin = dest;
            dest = adjacent(dest, dir);
            range--;
        }

        dest = origin;

        for (int i = 0; i < range; i++)
        {
            dest = adjacent(dest, dir);
        }
    }

    dest.x = std::max(dest.x, 0);

    if (dest.x >= map->width)
    {
        dest.x = map->width - 1;
    }

    dest.y = std::max(dest.y, -map_limits::rowBias);

    if (dest.y >= map->height - map_limits::rowBias)
    {
        dest.y = map->height - map_limits::rowBias - 1;
    }
}

void redirectShot(Game * game, Projectile * projectile)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const Map * map = &session->map;
    Position origin = projectile->cell;
    const Position muzzle = session->units.at(projectile->source).position;
    const int dir = roll(game, "deflect_projectile:1") % 8;
    Position dest = adjacent(origin, dir);
    const int range = projectile->weapon->range - staggeredDistance(muzzle.x, muzzle.y, origin.x, origin.y);
    projectile->x = origin.x * board::tilePixels;
    projectile->y = screenY(map, origin);
    projectile->height = projectile->frame = 0;
    projectile->delay = combat_rules::redirectDelayMs;
    projectile->redirected = false;
    bool miss = range < 0;
    int x{};
    int y{};

    traceRedirect(game, projectile, origin, dest, dir, range, x, y);

    if (!miss && (projectile->area != 0))
    {
        projectile->cell = dest;
        projectile->redirected = coveredByField(map, dest) && ((roll(game, "deflect_projectile:3") % 3) != 0);
    }
    else if (!miss && traceField(map, origin.x, origin.y, dest.x, dest.y, &x, &y, true))
    {
        dest = Position{.x = x, .y = y, .facing = 0};
        projectile->redirected = ((roll(game, "deflect_projectile:4") % 3) != 0);
        miss = !projectile->redirected;
    }
    else if (!miss)
    {
        miss = true;

        if (traceField(map, origin.x, origin.y, dest.x, dest.y, &x, &y, false))
        {
            redirectImpact(game, projectile, session, dest, miss, x, y);
        }
    }

    if (projectile->redirected)
    {
        projectile->target = fieldSource(session, dest);
    }

    int tx = dest.x * board::tilePixels;
    int ty = screenY(map, dest);
    int span = abs(tx - projectile->x);

    span = std::max(abs(ty - projectile->y), span);

    if (miss)
    {
        extendRay(map, projectile->x, projectile->y, &tx, &ty);
        projectile->hits = projectile->area = 0;
    }

    const int pending = battle->pending;
    const int delay = battle->delay;
    fly(battle, projectile, dir, tx, ty, span);

    if (miss)
    {
        battle->pending = field_action::idle;
        battle->delay = 0;
        battle->reacting = false;

        if (battle->trail_count < combat_rules::trailLimit)
        {
            battle->trails.at(battle->trail_count++) = *projectile;
        }

        projectile->remaining = 0;
    }
    else if (span <= combat_rules::shortSpan)
    {
        battle->pending = pending;
        battle->delay = delay;
    }
    else if ((projectile->area != 0) && !projectile->redirected)
    {
        battle->pending = field_action::focusCell;
        battle->area_focus = dest;
    }
}

void stepProjectile(Battle * battle, Projectile * projectile, int elapsed)
{
    /* Only a nonzero delay consumes elapsed time. The leading Kustom hit starts at zero, so
       its first visit just enters frame 1. */
    if (projectile->remaining != 0)
    {
        projectile->remaining -= elapsed;
    }

    if ((projectile->sheet < 0) || (projectile->remaining > 0))
    {
        return;
    }

    const int length = battle->missile_length.at(projectile->sheet).at(projectile->angle);
    const bool trailDisabled =
        (projectile->missile != Missile::None) || ((projectile->weapon->flags & 0x4000000fU) == 0x4000000b);
    const int trail = trailDisabled ? -1 : missileSheet(battle, projectile->weapon->secondary);

    /* A new sprite appears at the preceding position and advances on the following animation
       tick. */
    while ((projectile->remaining <= 0) && (projectile->frame < projectile->steps - 1))
    {
        const int j = projectile->frame++;
        projectile->remaining += battle->missiles.at(projectile->sheet).at(projectile->angle).at(j % length).duration;

        if ((trail < 0) || (battle->smoke_count == combat_rules::smokeLimit))
        {
            continue;
        }

        Smoke * puff = &battle->smoke.at(battle->smoke_count++);
        *puff = Smoke{.direction = projectile->angle, .sheet = trail};
        projectilePosition(projectile, j, &puff->x, &puff->y, &puff->height);
    }
}

/* A vehicle hit leaves a one-shot explosion followed by twenty smoke cycles. Neither
   effect holds up the battle phase. */
void tickBurst(Battle & battle, VehicleBurst & burst, int elapsed)
{
    if (burst.cycles == 0)
    {
        return;
    }

    if (burst.delay == 0)
    {
        burst.delay = (burst.frame != 0) ? battle.wreck_smoke.front().duration : battle.explosion.front().duration;
    }
    else
    {
        burst.delay -= elapsed;
    }

    while (burst.delay <= 0)
    {
        burst.frame++;

        if (burst.frame == combat_rules::effectFrames)
        {
            /* The newly allocated smoke sprite starts next tick. */
            burst.delay = 0;
            break;
        }

        if (burst.frame == combat_rules::lastSmokeFrame)
        {
            if ((--burst.cycles) == 0)
            {
                battle.burning--;
                break;
            }

            burst.frame = combat_rules::effectFrames;
        }

        const Pose & pose = burst.frame < combat_rules::effectFrames
                                ? battle.explosion.at(burst.frame)
                                : battle.wreck_smoke.at(burst.frame - combat_rules::effectFrames);
        burst.delay += pose.duration;
    }
}

void tickWrecks(Battle & battle, int elapsed)
{
    for (auto & loss : std::span{battle.fallen}.first(battle.fallen_count))
    {
        tickBurst(battle, loss.burst, elapsed);
    }

    for (auto & burst : battle.vortexBursts)
    {
        tickBurst(battle, burst.animation, elapsed);
    }

    std::erase_if(battle.vortexBursts, [](const VortexBurst & burst) { return burst.animation.cycles == 0; });
}

} // namespace

namespace
{

void advanceClouds(int elapsed, Battle * battle, int & visible)
{
    for (int i = 0; i < battle->cloud_count; i++)
    {
        Cloud cloud = battle->clouds.at(i);
        const auto & steps = battle->collapse.at(cloud.action);

        if (cloud.delay == 0)
        {
            cloud.delay = steps.at(0).duration;
        }
        else
        {
            cloud.delay -= elapsed;
        }

        constexpr int collapseFrames = 7;

        while (cloud.delay <= 0)
        {
            cloud.frame++;

            if ((cloud.frame >= collapseFrames) || (steps.at(cloud.frame).count == 0))
            {
                break;
            }

            cloud.delay += steps.at(cloud.frame).duration;
        }

        if ((cloud.frame < collapseFrames) && (steps.at(cloud.frame).count != 0))
        {
            battle->clouds.at(visible++) = cloud;
        }
    }
}

void advanceLeaks(int elapsed, Session * session, Battle * battle)
{
    for (HullSmoke & puff : battle->leaks)
    {
        if ((session->units.at(puff.unitIndex).flags & unit_flag::destroyed) != 0U)
        {
            puff.cycles = 0;
            continue;
        }

        const auto steps =
            puff.bursting ? std::span<const Pose>{battle->collapse.at(2)} : std::span<const Pose>{battle->hull_smoke};

        if (puff.delay == 0)
        {
            puff.delay = steps.front().duration;
        }
        else
        {
            puff.delay -= elapsed;
        }

        while (puff.delay <= 0)
        {
            puff.frame++;

            if (std::cmp_greater_equal(puff.frame, steps.size()) || (steps.subspan(puff.frame).front().count == 0))
            {
                puff.frame = 0;

                if (puff.bursting)
                {
                    // The callback creates a new attached sprite for the next tick.
                    puff.bursting = false;
                    puff.delay = 0;
                    break;
                }

                if ((--puff.cycles) == 0)
                {
                    break;
                }
            }

            puff.delay += steps.subspan(puff.frame).front().duration;
        }
    }

    std::erase_if(battle->leaks, [](const HullSmoke & puff) { return puff.cycles == 0; });
}

void advanceSmoke(int elapsed, Battle * battle, int & visible)
{
    for (int i = 0; i < battle->smoke_count; i++)
    {
        Smoke puff = battle->smoke.at(i);
        const auto & steps = battle->missiles.at(puff.sheet).at(puff.direction);
        const int length = battle->missile_length.at(puff.sheet).at(puff.direction);

        if (puff.remaining == 0)
        {
            puff.remaining = steps.at(0).duration;
        }
        else
        {
            puff.remaining -= elapsed;
        }

        while ((puff.remaining <= 0) && (++puff.frame < length))
        {
            puff.remaining += steps.at(puff.frame).duration;
        }

        if (puff.frame < length)
        {
            battle->smoke.at(visible++) = puff;
        }
    }
}

void advanceTrails(int elapsed, Battle * battle, int & visible)
{
    for (int i = 0; i < battle->trail_count; i++)
    {
        Projectile projectile = battle->trails.at(i);
        stepProjectile(battle, &projectile, elapsed);

        if (projectile.remaining > 0)
        {
            battle->trails.at(visible++) = projectile;
        }
    }

    battle->trail_count = visible;
    visible = 0;

    for (int i = 0; i < battle->secondary_count; i++)
    {
        Blast burst = battle->secondary.at(i);
        burst.remaining -= elapsed;

        while ((burst.remaining <= 0) && (++burst.frame < combat_rules::effectFrames))
        {
            burst.remaining += battle->explosion.at(burst.frame).duration;
        }

        if (burst.frame < combat_rules::effectFrames)
        {
            battle->secondary.at(visible++) = burst;
        }
    }

    battle->secondary_count = visible;
    /* Each center flash owns its callback. An active casualty keeps its completion delay even
       if the flash ends first. */
    int active = 0;

    for (int i = 0; i < battle->blast_count; i++)
    {
        Blast blast = battle->blasts.at(i);

        /* A new sprite advances on the next tick. */
        if (blast.remaining == 0)
        {
            blast.remaining = battle->flash.front().duration;
            exposeImpact(*battle, blast);
        }
        else
        {
            blast.remaining -= elapsed;
        }

        while ((blast.remaining <= 0) && (++blast.frame < combat_rules::effectFrames))
        {
            blast.remaining += battle->flash.at(blast.frame).duration;
            exposeImpact(*battle, blast);
        }

        if (blast.frame < combat_rules::effectFrames)
        {
            battle->blasts.at(active++) = blast;
        }
        else if ((battle->pending != field_action::complete) && (battle->pending != field_action::barrage))
        {
            battle->pending = field_action::pause;
            battle->delay = combat_rules::impactDelayMs;
        }
    }

    battle->blast_count = active;
}

void destroyTarget(Game & game, Unit & target, const char * site)
{
    while (((target.flags & unit_flag::squad) != 0U) && (survivors(&target) > 1))
    {
        removeMember(&game, &target, true);
    }

    impactLoss(&game, &target, site);
}

void warpImpact(Game & game, const Projectile & shot)
{
    if (shot.target < 0)
    {
        return;
    }

    auto & unit = game.session.units.at(shot.target);

    if ((unit.flags & unit_flag::destroyed) != 0U)
    {
        return;
    }

    if ((unit.flags & unit_flag::titan) != 0U)
    {
        absorbDamage(&game, &unit, 0);
        absorbDamage(&game, &unit, 0);

        if (absorbDamage(&game, &unit, shot.payload))
        {
            impactSound(&game, false);
            return;
        }
    }

    destroyTarget(game, unit, "missile_flight:1");
}

bool barrageImpact(Game & game, Projectile & shot)
{
    auto & battle = *game.session.battle;
    const auto & map = game.session.map;
    battle.pending = shot.payload != 0 ? field_action::barrage : field_action::pause;
    battle.delay = shot.payload != 0 ? 0 : combat_rules::barragePauseMs;
    shot.area = combat_rules::barrageShots;
    areaHit(&game, &shot);

    if (shot.payload == 0)
    {
        return false;
    }

    shot.payload--;
    const int direction = roll(&game, "missile_flight:1") % board::directions;
    auto end = shot.cell;

    for (int i = 0; i < 3; i++)
    {
        end = adjacent(end, direction);
    }

    // At a corner the original clips only X. Keep both axes inside the
    // biased grid before looking up terrain and computing the next ray.
    end.x = std::clamp(end.x, 0, map.width - 1);
    end.y = std::clamp(end.y, -map_limits::rowBias, map.height - map_limits::rowBias - 1);

    int height = 0;
    projectilePosition(&shot, shot.frame, &shot.x, &shot.y, &height);
    shot.height = shot.endHeight = combat_rules::missileRise;
    shot.angle = direction;
    shot.dx = (end.x * board::tilePixels) - shot.x;
    shot.cell = end;
    shot.dy = screenY(&map, end) - shot.y;
    shot.steps = (std::max(abs(shot.dx), abs(shot.dy)) / Projectile::flightStep) + 1;
    shot.remaining = 1;
    shot.frame = 0;
    return true;
}

void updateLiftBeam(Session * session, Battle * battle, int first, Projectile & p, int elapsed)
{
    /* The first beam attaches to the victim. The last holds the
       payload until landing, even after the middle beams expire. */
    if (p.first_beam && (p.remaining <= 0))
    {
        for (int j = first; j < battle->shot_count; j++)
        {
            if (!battle->shots.at(j).lift || (battle->shots.at(j).target != p.target))
            {
                continue;
            }

            battle->shots.at(j).beam_delay = -1;
            break;
        }
    }

    if (p.beam_delay != 0)
    {
        const auto & beam = battle->lift_beam.at(
            static_cast<size_t>((session->units.at(p.target).unitType->flags & unit_type_flag::wide) != 0U));

        if (p.beam_delay < 0)
        {
            p.beam_delay = beam.at(0).duration;
        }
        else
        {
            p.beam_delay -= elapsed;
        }

        while (p.beam_delay <= 0)
        {
            p.beam_frame = binary::toggleLowBit(p.beam_frame);
            p.beam_delay += beam.at(p.beam_frame).duration;
        }
    }
}

bool resolveProjectile(Game * game,
                       int elapsed,
                       Session * session,
                       Battle * battle,
                       int & first,
                       int & previous,
                       int i,
                       Projectile & p)
{
    if (!p.dropping)
    {
        stepProjectile(battle, &p, elapsed);
    }

    if (p.redirected && (p.remaining <= 0))
    {
        redirectShot(game, &p);
    }

    updateLiftBeam(session, battle, first, p, elapsed);

    if (p.lift && (p.dropping || (p.remaining <= 0)) && !dropVictim(game, &p, elapsed))
    {
        return true;
    }

    if ((p.remaining <= 0) && (p.missile != Missile::None))
    {
        if (p.missile == Missile::Vortex)
        {
            combat_effects::startVortex(*game, p);
            return true;
        }

        if (p.missile == Missile::Warp)
        {
            warpImpact(*game, p);
            return true;
        }

        if (!barrageImpact(*game, p))
        {
            return true;
        }
    }

    if (p.remaining > 0)
    {
        if (i < battle->volley_start)
        {
            previous++;
        }

        battle->shots.at(--first) = p;
        return true;
    }

    if (p.pulsa)
    {
        startPulse(game, &p);
        return true;
    }

    if (p.area != 0)
    {
        areaHit(game, &p);
        return true;
    }

    return false;
}

void resolveImpact(Game * game, Session * session, const Projectile & p, Unit * t)
{
    if (p.hits == impact_result::intercepted)
    {
        impactSound(game, true);
        combat_effects::shieldHit(game, t, p.weapon, true);
    }
    else if (p.hits == impact_result::stopped)
    {
        impactSound(game, false);

        if (combat_rules::penetrationFactor * p.weapon->penetration / combat_rules::penetrationScale >
            averageArmour(&session->units.at(p.source), t))
        {
            int16_t * loss = &session->losses.at(t->side).at(t->detachment);
            *loss = chargeLoss(*loss, t, 3);
        }
    }
    else if (!absorbDamage(game, t, 1))
    {
        impactLoss(game, t, "resolve_projectile:1");

        if ((t->flags & unit_flag::squad) != 0U)
        {
            for (int j = 1; j < p.hits; j++)
            {
                casualty(game, t, "resolve_projectile:2");
            }
        }
    }
    else
    {
        impactSound(game, false);
    }
}

void vortexLoss(Game & game, Unit & unit)
{
    // Vortex victims make the usual loss sound, but never roll a falling
    // direction or enter the saved wreck list. The burst has its own lifetime.
    const bool infantry = (unit.unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry;

    while (infantry && (survivors(&unit) > 1))
    {
        removeMember(&game, &unit, false);
        lossSound(&game, &unit);
    }

    if (game.observeAttack != nullptr)
    {
        const char * site = "barrage_event:2";

        if (infantry)
        {
            site = "barrage_event:1";
        }
        else if ((unit.flags & unit_flag::titan) != 0U)
        {
            site = "barrage_event:3";
        }

        game.observeAttack(site, std::to_underlying(unit.id), unit.uses);
    }

    if ((unit.flags & unit_flag::destroyed) == 0U)
    {
        removeMember(&game, &unit, false);
        lossSound(&game, &unit);
    }

    if (!infantry)
    {
        auto & battle = *game.session.battle;
        battle.vortexBursts.push_back(VortexBurst{
            .x = unit.position.x * board::tilePixels,
            .y = screenY(&game.session.map, unit.position),
            .animation = {.cycles = combat_rules::smokeCycles},
        });
        battle.burning++;
    }
}

} // namespace

void combat_effects::vortexDamage(Game & game, const Pulse & field)
{
    auto & session = game.session;

    for (int i = 0; i < session.count; i++)
    {
        auto & unit = session.units.at(i);

        if (((unit.flags & unit_flag::inactive) != 0U) ||
            (staggeredDistance(unit.position.x, unit.position.y, field.center.x, field.center.y) + unit.altitude > 1))
        {
            continue;
        }

        if ((unit.flags & unit_flag::titan) == 0U)
        {
            vortexLoss(game, unit);
            continue;
        }

        const int rolls = 1 + (roll(&game, "barrage_event:4") % 5);
        int x = 0;
        int y = 0;

        for (int j = 0; j < rolls; j++)
        {
            const int result = impact(&game, &unit, &unit, field.weapon, &x, &y);

            if (result == impact_result::intercepted)
            {
                impactSound(&game, true);
                shieldHit(&game, &unit, field.weapon, true);
            }
            else if (result > 0)
            {
                if (absorbDamage(&game, &unit, 1))
                {
                    impactSound(&game, false);
                }
                else
                {
                    vortexLoss(game, unit);
                }
            }
        }
    }
}

void combat_effects::beginCrash(Game & game, Unit & unit, Fallen & item)
{
    auto & battle = *game.session.battle;
    battle.pending = field_action::crashing;
    battle.delay = 0;
    item.crashingUnit = game.session.unitIndex(&unit) + 1;
    item.crashDepth = unit.altitude;
    item.y -= unit.altitude - unit.flight_delta;
    item.shadowY = item.y + unit.altitude + 3;
    item.crashSteps = (unit.altitude / board::elevationStep) * static_cast<int>(unit.art->crash->aircraft.front().size());
    item.shadowDepth = combat_rules::shadowDepth;
    item.crashFrame = 0;
    item.falling_ms = 0;
    // air_pose commits the landing immediately. The sprite carries its own height.
    unit.altitude = 0;
}

bool combat_effects::advanceCrash(Game & game, Fallen & item, int elapsed)
{
    auto & session = game.session;
    auto & battle = *session.battle;
    const int index = item.crashingUnit - 1;
    const auto & unit = session.units.at(index);
    const auto & art = *unit.art->crash;
    const auto direction = board::heading(item.frame);
    const auto & frames = art.aircraft.at(direction);
    const auto & shadows = art.shadow.at(direction);

    if (item.falling_ms != 0)
    {
        item.falling_ms -= elapsed;
    }

    while (item.falling_ms <= 0)
    {
        if (item.crashFrame == item.crashSteps)
        {
            item.crashingUnit = 0;
            item.falling_ms = 0;
            battle.pending = !battle.no_selection && (session.selected == index) ? field_action::complete : field_action::pause;
            battle.delay = combat_rules::pauseMs;
            crashSound(game);
            item.burst.cycles = combat_rules::smokeCycles;
            battle.burning++;
            return true;
        }

        const auto frame = static_cast<size_t>(item.crashFrame) % frames.size();
        const auto & pose = frames.at(frame);
        const auto & step = pose.layers.front().ordinary;
        item.y += step.dy;
        item.crashDepth += step.z;
        item.shadowY += step.dy + shadows.at(frame).layers.front().ordinary.dy;
        item.shadowDepth += step.z + shadows.at(frame).layers.front().ordinary.z;
        item.falling_ms += pose.duration;
        item.crashFrame++;
    }

    return false;
}

namespace
{

void advanceShields(Battle * battle, int elapsed)
{
    std::erase_if(battle->shields,
                  [battle, elapsed](ShieldFlash & flash)
                  {
                      const auto & frames = battle->shieldArt.at(flash.bank);

                      if (flash.delay == 0)
                      {
                          flash.delay = frames.front().duration;
                      }
                      else
                      {
                          flash.delay -= elapsed;
                      }

                      while (flash.delay <= 0)
                      {
                          flash.frame++;

                          if (std::cmp_greater_equal(flash.frame, frames.size()))
                          {
                              return true;
                          }

                          flash.delay += frames.at(flash.frame).duration;
                      }

                      return false;
                  });
}

void advanceVolley(Game * game, int elapsed, Session * session, Battle * battle)
{
    /* New sprites go to the front, so the last mount resolves first on simultaneous impacts. A
       destroyed target is then absent from earlier shots' splash damage. Compact toward the
       end to preserve launch order between ticks. */
    int first = battle->shot_count;
    int previous = 0;

    for (int i = battle->shot_count - 1; i >= 0; i--)
    {
        Projectile p = battle->shots.at(i);

        if (resolveProjectile(game, elapsed, session, battle, first, previous, i, p))
        {
            continue;
        }

        if (p.hits == 0)
        {
            continue;
        }

        Unit * t = &session->units.at(p.target);

        if (battle->pending != field_action::complete)
        {
            battle->pending = field_action::pause;
            battle->delay = combat_rules::pauseMs;
        }

        if ((t->flags & unit_flag::destroyed) != 0U)
        {
            continue;
        }

        resolveImpact(game, session, p, t);
    }

    battle->shot_count -= first;

    if ((first != 0) && (battle->shot_count != 0))
    {
        memmove(battle->shots.data(), &battle->shots.at(first), battle->shot_count * sizeof *battle->shots.data());
    }

    battle->volley_start = previous;
}

} // namespace

void advanceProjectiles(Game * game, int elapsed)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    advanceShields(battle, elapsed);

    if (battle->burning != 0)
    {
        tickWrecks(*battle, elapsed);
    }

    if ((battle->pulse_count != 0) || (battle->push_count != 0))
    {
        advancePulses(game, elapsed);
    }

    int visible = 0;
    advanceClouds(elapsed, battle, visible);
    battle->cloud_count = visible;
    advanceLeaks(elapsed, session, battle);
    visible = 0;
    advanceSmoke(elapsed, battle, visible);
    battle->smoke_count = visible;
    visible = 0;
    advanceTrails(elapsed, battle, visible);
    advanceVolley(game, elapsed, session, battle);

    /* Impacted units advance after projectiles. Vehicles hit by the same splash finish newest
       sprite first, reversing the hit order. */
    for (int i = battle->fallen_count - 1; i >= 0; i--)
    {
        Fallen * item = &battle->fallen.at(i);

        if (item->crashingUnit != 0)
        {
            if (combat_effects::advanceCrash(*game, *item, elapsed))
            {
                battle->loss_order.at(battle->recorded_count++) = i;
            }

            continue;
        }

        if (item->blast_owner != 0)
        {
            startBlasts(game, item);
        }

        if (item->falling_ms <= 0)
        {
            continue;
        }

        item->falling_ms -= elapsed;

        if (item->falling_ms <= 0)
        {
            battle->loss_order.at(battle->recorded_count++) = i;
        }
    }
}
