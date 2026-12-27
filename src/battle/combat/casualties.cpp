#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/map/structures.hpp"
#include "battle/turn/turn.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/structures.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{

constexpr int casualtyDelayMs = 500;
constexpr int shadowDepth = -6;

} // namespace

namespace
{

void beginCasualty(BattleGame & game, const Unit * target)
{
    MatchState * session = &game.session;
    Battle * battle = session->battle.get();

    game.events(battle_event::MotionStopped{.unitIndex = session->unitIndex(target)});

    if (!battle->no_selection && (target == &session->units.at(session->selected)))
    {
        battle->phase.finishUnit(casualtyDelayMs);
    }
}

void combatFieldLoss(BattleGame & game, const Unit & target)
{
    // The deflection footprint disappears immediately, while the detached
    // field plays its final sequence at the wreck.
    rebuildFields(&game.session);
    game.events(battle_event::FieldLost{.unitIndex = game.session.unitIndex(&target)});
}

void loseUnit(BattleGame & game, Unit * target, bool armed, int16_t * loss)
{
    MatchState * session = &game.session;
    int & points = session->armies.at(target->side).points;
    points = std::max(0, points - target->unitType->price);
    *loss = chargeLoss(*loss, target, 0);
    target->flags |= unit_flag::destroyed;
    target->detached = true;

    if (target->unitType->key == unit_key::dragster)
    {
        combatFieldLoss(game, *target);
    }

    target->route = Route{};
    target->target = -1;
    target->undo.valid = false;
    bool empty = session->armies.at(target->side).vacancies.at(target->detachment) == 0U;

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
        session->armies.at(target->side).detachmentFlags.at(target->detachment) |= detachment_flag::empty;
        checkPlayer(session, target->side);
    }

    if (armed && ((target->unitType->flags & unit_type_flag::noWreck) == 0U))
    {
        markWreck(&session->map, target->unitType, target->position, unitFrame(target));
    }

    refreshStructures(session, target->position, target->position);
}

int loseMember(BattleGame & game, Unit * target, bool armed)
{
    beginCasualty(game, target);
    MatchState * session = &game.session;
    int16_t * loss = &session->armies.at(target->side).losses.at(target->detachment);
    int member = 4;
    const int children = combat_rules::survivors(target) - 1;

    if (((target->flags & unit_flag::squad) != 0U) && (children > 0))
    {
        *loss = chargeLoss(*loss, target, 3);
        int rank = Dice{game.rng}.roll("remove_figure:1") % children;

        for (int i = 0; i < 4; i++)
        {
            if (target->isAlive(i) && ((rank--) == 0))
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

} // namespace

void combat_effects::beginCrash(BattleGame & game, Unit & unit, Fallen & item)
{
    auto & battle = *game.session.battle;
    battle.phase.crash();
    item.crashingUnit = game.session.unitIndex(&unit) + 1;
    item.crashDepth = unit.altitude;
    item.y -= unit.altitude - unit.flight_delta;
    item.shadowY = item.y + unit.altitude + 3;
    item.crashSteps = (unit.altitude / board::elevationStep) * static_cast<int>(UnitTiming::actionFrames);
    item.shadowDepth = shadowDepth;
    item.crashFrame = 0;
    item.falling_ms = 0;
    // air_pose commits the landing immediately. The sprite carries its own height.
    unit.altitude = 0;
}

namespace
{

/* Record the actual sprite position. A completed walk can stop a few pixels short of the
   projected formation. */
combat::Point bodyPosition(const MatchState & session, const Unit & unit, int member)
{
    const bool squad = (unit.flags & unit_flag::squad) != 0U;

    if (squad && unit.arrived)
    {
        return {.x = unit.members.at(member).x, .y = unit.members.at(member).y};
    }

    int dx = 0;
    int dy = 0;

    if (squad)
    {
        memberOffset(unit, session.viewOf(unit), member, &dx, &dy);
    }

    return {.x = (unit.position.x * board::tilePixels) + dx, .y = groundY(&session.map, unit.position) + dy};
}

void showCasualty(BattleGame & game, Unit * target, int member)
{
    MatchState * session = &game.session;
    UnitView & unitView = session->viewOf(*target);
    Battle * battle = session->battle.get();
    game.events(battle_event::MemberLost{.unitIndex = session->unitIndex(target)});
    const int turn = Dice{game.rng}.roll(member == 4 ? "raw_casualty:1" : "remove_figure:2") % 3;
    const bool squad = (target->flags & unit_flag::squad) != 0U;
    Fallen * item = &battle->fallen.at(battle->fallen_count);
    item->in_squad = squad;
    item->key = target->unitType->key;
    item->cell = target->position;
    const combat::Point point = bodyPosition(*session, *target, member);
    item->x = point.x;
    item->y = point.y;
    battle->fallen_count++;

    if (squad)
    {
        target->memberDelays.at(member) = 0;

        /* A reused child sprite stays hidden until reload. A falling leader, by contrast, becomes
           visible immediately. */
        if ((member == 4) || isSeenBy(*target, session->owner))
        {
            unitView.fallen.at(member) = battle->fallen_count;
        }
    }

    const int frame = unitFrame(target);
    constexpr unsigned dugInBit = 0x1000U;
    constexpr unsigned fallingPose = 0x400U;
    const bool dugIn = member == 4 ? binary::masked(frame, dugInBit) != 0 : unitView.childDugIn;
    const auto direction = static_cast<unsigned>(board::heading(frame + turn - 1));
    item->frame = static_cast<int>(fallingPose | (dugIn ? dugInBit : 0U) | direction);

    if ((target->flags & unit_flag::aircraft) != 0U)
    {
        combat_effects::beginCrash(game, *target, *item);
        return;
    }

    /* Record infantry immediately. Vehicles enter the persisted list only after their 500 ms
       pose ends. */
    if (item->in_squad || ((target->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::mounted))
    {
        battle->loss_order.at(battle->recorded_count++) = battle->fallen_count - 1;
    }
    else
    {
        item->falling_ms = casualtyDelayMs;
    }

    if (!item->in_squad && (target->timing->channels > 1))
    {
        game.events(
            battle_event::VehicleWrecked{.unitIndex = session->unitIndex(target), .fallenIndex = battle->fallen_count - 1});
    }
}

Unit * passenger(MatchState * session, const Unit * transport, int passengerOrder)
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

void removePassengers(BattleGame & game, Unit * target)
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
                frame.transport->memberDelays.at(frame.member) = 0;
            }

            pending.pop_back();
            continue;
        }

        Unit * current = passenger(&game.session, frame.transport, frame.passengerOrder++);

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

            current->memberDelays.at(member) = 0;
        }
    }
}

} // namespace

void combat::removeMember(BattleGame & game, Unit * target, bool armed)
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
        target->memberDelays.at(member) = 0;
    }
}

void combat::thinSquad(BattleGame & game, Unit * target)
{
    while (((target->flags & unit_flag::squad) != 0U) && (combat_rules::survivors(target) > 1))
    {
        combat::removeMember(game, target, true);
    }
}

void combat::removeAllMembers(BattleGame & game, Unit * target, bool armed)
{
    while ((target->flags & unit_flag::destroyed) == 0U)
    {
        combat::removeMember(game, target, armed);
    }
}

void combat::casualty(BattleGame & game, Unit * unit, const char * site)
{
    game.events(battle_event::ActionTraced{.site = site, .unitIndex = game.session.unitIndex(unit)});

    combat::removeMember(game, unit, true);
}

void combat::impactLoss(BattleGame & game, Unit * unit, const char * site)
{
    const Battle * battle = game.session.battle.get();
    const int before = battle->fallen_count;
    combat::casualty(game, unit, site);

    if ((battle->fallen_count > before) && ((unit->flags & (unit_flag::squad | unit_flag::aircraft)) == 0U) &&
        ((unit->unitType->flags & unit_type_flag::kindMask) != unit_type_flag::mounted))
    {
        game.events(battle_event::WreckIgnited{.fallenIndex = before});
    }
}

void withdrawLoss(BattleGame * game, Unit * unit)
{
    /* No weapon: the children are removed in random order, but there
       are no falling-pose draws, blocked cells or battle-list entries. */
    game->events(battle_event::ActionTraced{.site = "withdraw_actors:1", .unitIndex = game->session.unitIndex(unit)});

    combat::removeAllMembers(*game, unit, false);
}

bool combat_effects::advanceCrash(BattleGame & game, int fallenIndex, int elapsed)
{
    auto & session = game.session;
    auto & battle = *session.battle;
    Fallen & item = battle.fallen.at(fallenIndex);
    const int index = item.crashingUnit - 1;
    const auto & unit = session.units.at(index);
    const auto & steps = unit.timing->crash.at(board::heading(item.frame));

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

            if (!battle.no_selection && (session.selected == index))
            {
                battle.phase.finishUnit(combat_rules::pauseMs);
            }
            else
            {
                battle.phase.pause(combat_rules::pauseMs);
            }

            game.events(battle_event::UnitCrashed{.unitIndex = index});
            game.events(battle_event::WreckIgnited{.fallenIndex = fallenIndex});
            return true;
        }

        const CrashStep & step = steps.at(static_cast<size_t>(item.crashFrame) % steps.size());
        item.y += step.dy;
        item.crashDepth += step.depth;
        item.shadowY += step.dy + step.shadowDy;
        item.shadowDepth += step.depth + step.shadowDepth;
        item.falling_ms += step.ms;
        item.crashFrame++;
    }

    return false;
}
