#include "io/save/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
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
    const bool extraRound = (regional || ((session.flags & session_flag::opening) != 0)) && review;
    const int limit = combatRoundLimit(session, regional && (slot == 0)) + static_cast<int>(extraRound);

    if ((battle.recordedCount != battle.fallenCount) || (session.round < 1) || (session.round > limit) ||
        (battle.shotCount != 0) || ((battle.blastCount != 0) && (!review || (slot != 0))) || (battle.pushCount != 0))
    {
        return false;
    }

    return battle.phase.idle() || ((slot == 0) && (battle.phase.is(Phase::Handover) || battle.phase.is(Phase::Withdrawing) ||
                                                   battle.phase.is(Phase::PulsesActive)));
}

bool canSaveMatch(const Session & session, int slot, bool regional)
{
    const auto flags = session.flags & ~session_flag::tacticalSave;

    if (!regional && (flags != session_flag::tutorial) && (flags != session_flag::quickBattle))
    {
        return (flags == session_flag::opening) && (session.difficulty == slot_rules::campaignDifficulty) &&
               (session.enemyRegion == 0);
    }

    if (((flags & session_flag::quickBattle) == 0) || (slot == 0))
    {
        return true;
    }

    return ((session.side == faction_id::imperial) || (session.side == faction_id::ork)) && hostile(session, 0, 1);
}

bool readBattleEntities(Reader & reader, Game & game, const BattleHeader & header)
{
    Session & session = game.session;
    Region & region = header.quick ? session.skirmish : session.regions.at(session.enemyRegion);

    if (!loadMap(game.root, header.quick ? session.quick_map.data() : region.map.data(), session.map) ||
        !restoreStructures(&reader, session.map) || !readObjectives(reader, session, region, header.quick))
    {
        return false;
    }

    if (!readPlayers(reader, game) || (session.count == 0) || (session.units.front().side != 0) || !restorePassengers(session))
    {
        return false;
    }

    // Only the incoming force must have cleared its engagement counters at handover.
    if ((header.phase != Phase::Idle) && (game.sharedTurn == 0))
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

    return (session.review == 0) || !isContested(session);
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
            scatterSquadMembers(session, session.units.at(i), CosmeticRandom{rng});
        }
    }

    return true;
}

bool checkBattleFields(Session & session, const BattleHeader & header)
{
    Battle & battle = *session.battle;

    // The saved flag describes the previous setup. Its last Dragster may have been destroyed.
    if (header.fields != static_cast<unsigned>(battle.forceFields))
    {
        const auto fallen = std::span{battle.fallen}.first(battle.fallenCount);

        if ((header.fields == 0U) || !std::ranges::contains(fallen, unit_key::dragster, &Fallen::key))
        {
            return false;
        }
    }

    // Only a hotseat player card survives entry. The turn and outgoing unit are saved separately.
    const bool handover = isHotseat(session) && ((session.turn != session.viewer) || (header.phase == Phase::Handover));

    if (handover)
    {
        battle.phase.handOver();
    }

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
    writeObjectives(writer, session, *battleRegion(session));
    writePlayers(writer, session);
    writeSelection(writer, session);

    if (session.battle->pulseCount == 0)
    {
        put32(&writer, 0);
    }
    else
    {
        const auto pulses = save_io::savePulses(*session.battle);

        if (pulses.bytes == nullptr)
        {
            writer.failed = true;
            return;
        }

        append(&writer, pulses.bytes, pulses.size);
    }

    writeFallen(&writer, *session.battle);
}

bool restoreBattle(Reader & reader, Game & game)
{
    Session & session = game.session;
    const auto header = readBattleHeader(reader, session, game.sharedTurn != 0);

    if (!header || !readBattleEntities(reader, game, *header))
    {
        return false;
    }

    const auto selection = readSelection(reader, session, header->phase);

    if ((selection == SelectionStatus::Invalid) || !loadSessionResources(&game) || !prepareBattle(&game) ||
        !readStrike(reader, session, selection) || !prepareRestoredUnits(reader, session, game.rng) ||
        !save_io::loadPulses(&game, &reader, header->phase) || !readFallen(&session, &reader))
    {
        return false;
    }

    // A null saved pointer is distinct from the first unit of side zero.
    session.battle->noSelection = selection == SelectionStatus::Empty;
    return checkBattleFields(session, *header);
}

} // namespace save_io
