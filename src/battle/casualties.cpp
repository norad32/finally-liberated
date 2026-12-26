#include "battle/casualties.hpp"
#include "battle/combat_rules.hpp"
#include "battle/geometry.hpp"
#include "battle/roll.hpp"
#include "battle/sound.hpp"
#include "fl/battle.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace combat_rules
{

constexpr int casualtyDelayMs = 500;
constexpr int shadowDepth = -6;
constexpr int infantryKind = 0x30;

} // namespace combat_rules

namespace
{

void beginCasualty(Game & game, Unit * target)
{
    Session * session = &game.session;
    Battle * battle = session->battle.get();

    battle_sound::stopMotion(game, *target);

    if (!battle->no_selection && (target == &session->units.at(session->selected)))
    {
        battle->pending = field_action::complete;
        battle->delay = combat_rules::casualtyDelayMs;
    }
}

void combatFieldLoss(Session & session, const Unit & target)
{
    // The deflection footprint disappears immediately, while the detached
    // field plays its final sequence at the wreck.
    rebuildFields(&session);
    session.battle->shields.push_back(ShieldFlash{.unitIndex = session.unitIndex(&target), .bank = ShieldFlash::dragster});
}

void loseUnit(Game & game, Unit * target, bool armed, int16_t * loss)
{
    constexpr int fieldGenerator = 3120;
    constexpr unsigned emptyDetachment = 0x40U;
    constexpr unsigned noWreck = 0x80000U;
    Session * session = &game.session;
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

    refreshRectangle(session, target->position, target->position);
}

int loseMember(Game & game, Unit * target, bool armed)
{
    beginCasualty(game, target);
    Session * session = &game.session;
    int16_t * loss = &session->losses.at(target->side).at(target->detachment);
    int member = 4;
    const int children = combat_rules::survivors(target) - 1;

    if (((target->flags & unit_flag::squad) != 0U) && (children > 0))
    {
        *loss = chargeLoss(*loss, target, 3);
        int rank = combat::roll(game, "remove_figure:1") % children;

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

} // namespace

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

namespace
{

/* Record the actual sprite position. A completed walk can stop a few pixels short of the
   projected formation. */
combat::Point bodyPosition(const Map & map, const Unit & unit, int member)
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
        memberOffset(&unit, member, &dx, &dy);
    }

    return {.x = (unit.position.x * board::tilePixels) + dx, .y = groundY(&map, unit.position) + dy};
}

void showCasualty(Game & game, Unit * target, int member)
{
    const Session * session = &game.session;
    Battle * battle = session->battle.get();
    battle_sound::casualty(game, *target);
    const int turn = combat::roll(game, member == 4 ? "raw_casualty:1" : "remove_figure:2") % 3;
    const bool squad = (target->flags & unit_flag::squad) != 0U;
    Fallen * item = &battle->fallen.at(battle->fallen_count);
    item->in_squad = squad;
    item->key = target->unitType->key;
    item->cell = target->position;
    const combat::Point point = bodyPosition(session->map, *target, member);
    item->x = point.x;
    item->y = point.y;
    battle->fallen_count++;

    if (squad)
    {
        target->rolls.at(member) = 0;

        /* A reused child sprite stays hidden until reload. A falling leader, by contrast, becomes
           visible immediately. */
        if ((member == 4) || ((target->flags & binary::bit(session->owner)) != 0U))
        {
            target->fallen.at(member) = battle->fallen_count;
        }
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
        combat_effects::beginCrash(game, *target, *item);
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
        item->falling_ms = combat_rules::casualtyDelayMs;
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

void removePassengers(Game & game, Unit * target)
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

            current->rolls.at(member) = 0;
        }
    }
}

} // namespace

void combat::removeMember(Game & game, Unit * target, bool armed)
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

void combat::thinSquad(Game & game, Unit * target, bool armed)
{
    while (((target->flags & unit_flag::squad) != 0U) && (combat_rules::survivors(target) > 1))
    {
        combat::removeMember(game, target, armed);
    }
}

void combat::casualty(Game & game, Unit * unit, const char * site)
{
    if (game.observeAttack != nullptr)
    {
        game.observeAttack(site, std::to_underlying(unit->id), unit->uses);
    }

    combat::removeMember(game, unit, true);
}

void combat::impactLoss(Game & game, Unit * unit, const char * site)
{
    Battle * battle = game.session.battle.get();
    const int before = battle->fallen_count;
    combat::casualty(game, unit, site);

    if ((battle->fallen_count > before) && ((unit->flags & (unit_flag::squad | unit_flag::aircraft)) == 0U) &&
        ((unit->unitType->flags & unit_type_flag::kindMask) != combat_rules::infantryKind))
    {
        battle->fallen.at(before).burst.cycles = combat_rules::smokeCycles;
        battle->burning++;
    }
}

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
        combat::removeMember(*game, unit, false);
    }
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
            battle_sound::crash(game);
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
