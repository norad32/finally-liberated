#include "io/save/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/io/save/fields.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "io/save/battle_header.hpp"
#include "io/save/battle_player.hpp"
#include "io/save/battle_unit.hpp"
#include "io/save/fallen.hpp"
#include "io/save/format.hpp"
#include "io/save/objectives.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/selection.hpp"
#include "io/save/writer.hpp"
#include "io/structures.hpp"
#include <algorithm>
#include <expected>
#include <span>

namespace save_io
{

namespace
{

bool canSaveTurn(const Session & session, int slot)
{
    const Battle & battle = *session.battle;
    const bool review = session.review != 0;

    if ((battle.recordedCount != battle.fallenCount) || (session.round < 1) ||
        (session.round > longestBattle + static_cast<int>(review)) || (battle.shotCount != 0) ||
        ((battle.blastCount != 0) && (!review || (slot != 0))) || (battle.pushCount != 0))
    {
        return false;
    }

    return battle.phase.idle() || ((slot == 0) && (battle.phase.is(Phase::Handover) || battle.phase.is(Phase::Withdrawing) ||
                                                   battle.phase.is(Phase::PulsesActive)));
}

bool canSaveMatch(const Session & session, int slot)
{
    if (((session.flags & session_flag::quickBattle) == 0) || (slot == 0))
    {
        return true;
    }

    return ((session.side == faction_id::imperial) || (session.side == faction_id::ork)) && hostile(session, 0, 1);
}

// The regiment on its way fights before the one that is always there.
bool restoreOpponent(Session & session, const Catalog & catalog)
{
    Region & region = session.regions.at(session.enemyRegion);
    Reader mobile = readerOf(region.mobile);

    if (!region.mobile.empty() && !readRegiment(&mobile, &region.enemy, &catalog))
    {
        return false;
    }

    return (session.forceCount == 0) || (region.enemy.detachmentCount != 0);
}

bool readBattleEntities(SaveReader & reader, Game & game, const BattleHeader & header)
{
    Session & session = game.session;
    Region & region = header.quick ? session.skirmish : session.regions.at(session.enemyRegion);

    const char * map = header.quick ? session.quick_map.data() : region.map.data();

    if (!loadMap(game.root, map, session.map))
    {
        return reader.reject(LoadFailure::ContentMissing, "cannot load the map {}", map);
    }

    if (!restoreStructures(&reader, session.map) || !readObjectives(reader, session, region, header.quick))
    {
        return reader.reject(LoadFailure::Damaged, "the buildings or objectives don't fit the map");
    }

    if (!readPlayers(reader, game))
    {
        return false;
    }

    if (session.count == 0)
    {
        return reader.reject(LoadFailure::Damaged, "no units are left");
    }

    if (!restorePassengers(session))
    {
        return reader.reject(LoadFailure::Damaged, "a passenger has no transport");
    }

    return true;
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

std::expected<void, SaveError> canSaveBattle(const Session & session, int slot)
{
    if (!session.battle || !canSaveMatch(session, slot))
    {
        return std::unexpected(SaveError{.kind = SaveFailure::Unsupported, .detail = "this battle can't be saved"});
    }

    if (!canSaveTurn(session, slot))
    {
        return std::unexpected(SaveError{.kind = SaveFailure::Busy, .detail = "an action is still running"});
    }

    if (!canSaveUnits(session, slot))
    {
        return std::unexpected(SaveError{.kind = SaveFailure::Busy, .detail = "a unit is boarding or in the air"});
    }

    return {};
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

bool restoreBattle(SaveReader & reader, Game & game)
{
    Session & session = game.session;
    const auto header = readBattleHeader(reader, session);

    if (!header)
    {
        return reader.reject(LoadFailure::Damaged, "the round, turn or battlefield doesn't fit");
    }

    if (!restoreOpponent(session, game.catalog))
    {
        return reader.reject(LoadFailure::Damaged, "the enemy regiment doesn't fit");
    }

    if (!readBattleEntities(reader, game, *header))
    {
        return false;
    }

    const auto saved = decode<battle_file::SelectionRecord>(reader);

    if (!saved)
    {
        return false;
    }

    const auto selection = restoreSelection(session, saved->selected, header->phase);

    if (selection == SelectionStatus::Invalid)
    {
        return reader.reject(LoadFailure::Damaged, "the selected unit doesn't exist");
    }

    if (!loadSessionResources(&game) || !prepareBattle(&game))
    {
        return reader.reject(LoadFailure::ContentMissing, "cannot load the pictures of the battle");
    }

    if (!restoreStrike(session, *saved, selection) || !prepareRestoredUnits(reader, session, game.rng) ||
        !save_io::loadPulses(&game, &reader, header->phase) || !readFallen(&session, &reader))
    {
        return reader.reject(LoadFailure::Damaged, "the aircraft, pulse fields or losses don't fit");
    }

    // A null saved pointer is distinct from the first unit of side zero.
    session.battle->noSelection = selection == SelectionStatus::Empty;
    return checkBattleFields(session, *header) || reader.reject(LoadFailure::Damaged, "the force fields don't fit");
}

} // namespace save_io
