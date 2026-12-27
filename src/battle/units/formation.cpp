#include "fl/battle/formation.hpp"
#include "fl/battle.hpp"
#include "fl/battle/ai_army.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace formation_rules
{

constexpr int spriteChoices = 10;
constexpr unsigned unitParked = unit_flag::strikeCraft | unit_flag::destroyed;
constexpr int flightClearance = 32;

} // namespace formation_rules

/* The member with the lowest delay gets the leader slot. */
void makeSquad(Unit * unit, CosmeticRandom random)
{
    int lowest = 0;
    const int children = squadSize(unit->unitType) - 1;

    for (int i = 0; i < children; i++)
    {
        unit->memberDelays.at(i) = 1 + (random.draw("roll_sprite:1") % formation_rules::spriteChoices);

        if (unit->memberDelays.at(i) < unit->memberDelays.at(lowest))
        {
            lowest = i;
        }
    }

    unit->memberDelays.at(board::leader) = 1 + (random.draw("roll_sprite:1") % formation_rules::spriteChoices);

    if (unit->memberDelays.at(board::leader) <= unit->memberDelays.at(lowest))
    {
        return;
    }

    const uint8_t best = unit->memberDelays.at(lowest);
    unit->memberDelays.at(lowest) = unit->memberDelays.at(board::leader);
    unit->memberDelays.at(board::leader) = best;
}

void clearLinesOfSight(MatchState * session, unsigned sides)
{
    for (Unit & unit : session->allUnits())
    {
        const unsigned owner = binary::bit(unit.side);

        if ((sides & owner) != 0U)
        {
            unit.flags = (unit.flags & ~unit_flag::lineOfSightMask) | owner;
        }
    }
}

/* A negative capacity is a base plus a seeded D6. Only Titans own a mutable copy of the
   weapon banks. */
void equipUnit(Unit * unit, Dice dice)
{
    const UnitType * unitType = unit->unitType;
    const UnitClass unitClass = unitType->unitClass();

    if (unitClass == UnitClass::Aircraft)
    {
        unit->flags |= unit_flag::aircraft;
    }

    if ((unitClass != UnitClass::Walker) && (unitClass != UnitClass::SuperHeavy) && (unitClass != UnitClass::Titan))
    {
        return;
    }

    unit->flags |= unit_flag::shielded;
    unit->capacity = binary::signExtend(unitType->capacity);

    if (unit->capacity < 0)
    {
        const char * site = unitClass == UnitClass::Titan ? "make_titan:1" : "make_shielded:1";
        unit->capacity = 1 - unit->capacity + (dice.roll(site) % board::dieSides);
    }

    if (unitClass != UnitClass::Titan)
    {
        return;
    }

    unit->flags |= unit_flag::titan;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if (unitType->weapon.at(i) != nullptr)
        {
            unit->mounted.at(i) = unitType->weapon.at(i);
        }

        unit->quantity.at(i) = binary::signExtend(unitType->first.at(i));
    }
}

namespace
{

void positionUnit(const Regiment::Strip * strip,
                  const MatchState * session,
                  const Position & anchor,
                  int & offset,
                  int first,
                  int j,
                  Unit * unit)
{
    unit->position = (strip != nullptr) ? strip->at(j) : Position{.x = 0, .y = -2, .facing = 1};

    /* A short regional strip still creates the trailing units.
       The unused grid cell retains the detachment's constructor heading. */
    if ((strip != nullptr) && (unit->position.y == -2))
    {
        unit->position.facing = anchor.facing;
    }

    if (session->count != first + 1)
    {
        offset += unit->unitType->isWide() ? 4 : 2;
    }

    unit->formation_x = static_cast<int16_t>((strip != nullptr) ? strip->at(j).x - anchor.x : offset);
    unit->formation_y = static_cast<int16_t>((strip != nullptr) ? strip->at(j).y - anchor.y : 0);
}

} // namespace

void addDetachment(BattleGame * game, int side, const DetachmentCard * card, int detachment, const Regiment::Strip * strip)
{
    MatchState * session = &game->session;
    session->armies.at(side).cards.at(detachment) = card;
    const Position anchor = (strip != nullptr) ? strip->front() : Position{.x = 0, .y = -2, .facing = 0};
    session->armies.at(side).anchors.at(detachment) = anchor;
    int offset = 0;
    const int first = session->count;
    int points = 0;

    for (int j = 0; j < card->count; j++)
    {
        /* The campaign retains the card's nominal order. Only marked
           slots allocate units, consume sprite draws and add points. */
        if ((strip == nullptr) && (session->force_count != 0) &&
            ((session->armies.at(side).roster.live.at(detachment) & regiment_field::unitBit(j)) == 0U))
        {
            continue;
        }

        Unit * unit = &session->units.at(session->count++);
        unit->unitType = card->unitTypes.at(j);
        points += unit->unitType->price;
        unit->target = -1;
        unit->detachment = detachment;
        unit->side = side;
        positionUnit(strip, session, anchor, offset, first, j, unit);
        unit->flags = teamMask(*session, unit->side);

        if (strip != nullptr)
        {
            armAiUnit(game->catalog, *unit, game->rng);
        }

        equipUnit(unit, Dice{game->rng});

        /* Retain the strip anchor but construct strike craft on the off-map row, above its
           terrain. */
        if (unit->isAircraft() && ((unit->unitType->flags & unit_type_flag::strikeCraft) != 0U))
        {
            session->armies.at(side).detachmentFlags.at(detachment) |= detachment_flag::parked;
            unit->flags |= formation_rules::unitParked;
            unit->position.x = 0;
            unit->position.y = -2;
            unit->formation_x = static_cast<int16_t>(-anchor.x);
            unit->formation_y = static_cast<int16_t>(-2 - anchor.y);
            const Cell * cell = mapCell(&session->map, 0, -2);
            unit->flight_floor = (cell != nullptr) ? binary::masked(cell->feature, board::heightMask) : 0;
            unit->altitude = unit->flight_floor + formation_rules::flightClearance;

            unit->altitude = std::max(unit->altitude, board::cruiseAltitude);
        }

        if (squadSize(unit->unitType) > 1)
        {
            unit->flags |= unit_flag::squad;
            makeSquad(unit, CosmeticRandom{game->rng});
        }
    }

    /* Count linked units before casualties. The detachment total also includes empty strategic
       slots. */
    session->armies.at(side).baseline.at(detachment) = static_cast<int16_t>((points != 0) ? points : 1);
    session->armies.at(side).vacancies.at(detachment) = card->count - (session->count - first);

    if (strip == nullptr)
    {
        session->armies.at(side).points += points;
    }
}
