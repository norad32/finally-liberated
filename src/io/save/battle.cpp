#include "io/save/battle.hpp"
#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/fields.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "io/save/battle_header.hpp"
#include "io/save/battle_player.hpp"
#include "io/save/battle_unit.hpp"
#include "io/save/campaign_stage.hpp"
#include "io/save/fallen.hpp"
#include "io/save/format.hpp"
#include "io/save/objectives.hpp"
#include "io/save/selection.hpp"
#include "io/save/writer.hpp"
#include "io/structures.hpp"
#include <algorithm>
#include <span>

namespace save_io
{

namespace
{

bool canSaveTurn(const Session & session, int slot, bool regional)
{
    const Battle & battle = *session.battle;
    const bool review = session.review != 0;
    const bool extraRound = (regional || ((session.flags & match_flag::opening) != 0)) && review;
    const int limit = combatRoundLimit(session, regional && (slot == 0)) + static_cast<int>(extraRound);

    if ((battle.recorded_count != battle.fallen_count) || (session.round < 1) || (session.round > limit) ||
        (battle.shot_count != 0) || ((battle.blast_count != 0) && (!review || (slot != 0))) || (battle.push_count != 0))
    {
        return false;
    }

    return (battle.pending == field_action::idle) ||
           ((slot == 0) && ((battle.pending == field_action::handover) || (battle.pending == field_action::withdraw) ||
                            (battle.pending == field_action::turnEffects)));
}

bool canSaveMatch(const Session & session, int slot, bool regional)
{
    const auto flags = session.flags & ~match_flag::tacticalSave;

    if (!regional && (flags != match_flag::tutorial) && (flags != match_flag::quickBattle))
    {
        return (flags == match_flag::opening) && (session.difficulty == slot_rules::campaignDifficulty) &&
               (session.enemy_region == 0);
    }

    if (((flags & match_flag::quickBattle) == 0) || (slot == 0))
    {
        return true;
    }

    return ((session.side == faction_id::imperial) || (session.side == faction_id::ork)) &&
           (session.faction.front() + session.faction.at(1) == slot_rules::factionSum) &&
           (session.hotseat || (session.enemy_budget <= slot_rules::computerBudget));
}

bool readBattleEntities(Reader & reader, Game & game, const BattleHeader & header)
{
    Session & session = game.session;
    Region & region = header.quick ? session.skirmish : session.regions.at(session.enemy_region);

    if (!loadMap(game.root, header.quick ? session.quick_map.data() : region.map.data(), &session.map) ||
        !restoreStructures(&reader, &session.map) || !readObjectives(reader, session, region, header.quick))
    {
        return false;
    }

    if (!readPlayers(reader, game) || (session.count == 0) || (session.units.front().side != 0) || !restorePassengers(&session))
    {
        return false;
    }

    // Only the incoming force must have cleared its engagement counters at handover.
    if ((header.pending != 0U) && (game.shared_turn == 0))
    {
        for (int i = 0; i < session.count; i++)
        {
            const Unit & unit = session.units.at(i);

            if ((unit.side == session.turn) && (unit.engagements != 0))
            {
                return false;
            }
        }
    }

    return (session.review == 0) || (session.points == 0) || (session.enemy_points == 0);
}

bool prepareRestoredUnits(const Reader & reader, Session & session, Random & rng)
{
    if (reader.failed || (reader.left < slot_rules::selectionBytes))
    {
        return false;
    }

    // Every load prepares the units once. Entering the controller adds a second pass;
    // a reload inside the battle loop returns directly to tactical play.
    for (int pass = 0; pass < (session.resumed_loop ? 1 : 2); pass++)
    {
        for (int i = 0; i < session.count; i++)
        {
            scatterSquadMembers(&session.units.at(i), &rng);
        }
    }

    return true;
}

bool checkBattleFields(Session & session, const BattleHeader & header)
{
    Battle & battle = *session.battle;

    // The saved flag describes the previous setup. Its last Dragster may have been destroyed.
    if (header.fields != static_cast<unsigned>(battle.fields))
    {
        constexpr int fieldUnit = 3120;
        const auto fallen = std::span{battle.fallen}.first(battle.fallen_count);

        if ((header.fields == 0U) || !std::ranges::contains(fallen, fieldUnit, &Fallen::key))
        {
            return false;
        }
    }

    // Only a hotseat player card survives entry. The turn and outgoing unit are saved separately.
    const bool handover = session.hotseat && ((session.turn != session.owner) || (header.pending == field_action::handover));
    battle.pending = handover ? field_action::handover : field_action::idle;
    return true;
}

} // namespace

bool canSaveBattle(const Session & session, int slot)
{
    const bool regional = isRegionalBattle(session);
    return session.battle && canSaveTurn(session, slot, regional) && (slot >= 0) && canSaveMatch(session, slot, regional) &&
           canSaveUnits(session, slot, regional);
}

void writeBattle(Writer & writer, const Session & session)
{
    writeBattleHeader(writer, session);
    structure_io::write(writer, session.map);
    writeObjectives(writer, session, *battleRegion(&session));
    writePlayers(writer, session);
    writeSelection(writer, session);

    if (session.battle->pulse_count == 0)
    {
        put32(&writer, 0);
    }
    else
    {
        const auto fields = combat_effects::saveFields(*session.battle);

        if (fields.bytes == nullptr)
        {
            writer.failed = true;
            return;
        }

        append(&writer, fields.bytes, fields.size);
    }

    writeFallen(&writer, *session.battle);
}

bool restoreBattle(Reader & reader, Game & game)
{
    Session & session = game.session;
    const auto header = readBattleHeader(reader, session, game.shared_turn != 0);

    if (!header || !readBattleEntities(reader, game, *header))
    {
        return false;
    }

    const auto selection = readSelection(reader, session, header->pending);

    if ((selection == SelectionStatus::Invalid) || !trainingResources(&game) || !prepareBattle(&game) ||
        !readStrike(reader, session, selection) || !prepareRestoredUnits(reader, session, game.rng) ||
        !combat_effects::loadFields(&game, &reader, header->pending) || !readFallen(&session, &reader))
    {
        return false;
    }

    // A null saved pointer is distinct from the first unit of side zero.
    session.battle->no_selection = selection == SelectionStatus::Empty;
    return checkBattleFields(session, *header);
}

} // namespace save_io
