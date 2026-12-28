#include "io/save/staging.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/battle.hpp"
#include "io/save/header.hpp"
#include "io/save/load_log.hpp"
#include "io/save/session.hpp"
#include <bit>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

void initialiseStage(Game & next, const Game & game, const SaveGame & saved, bool validating)
{
    next.root = game.root;
    next.playMode = static_cast<int>(saved.playMode);
    next.font = Asset::borrow(game.font.asFile());
    next.x = game.x;
    next.y = game.y;
    next.cursor_moved = game.cursor_moved;
    static_cast<Catalogue &>(next.catalogue) = game.catalogue.asCatalogue();
    next.extra_clock_env = game.extra_clock_env;
    next.nextUnitId = game.nextUnitId;
    next.random = game.random;

    // The preflight's construction draws are not part of the running session's event stream.
    if (validating)
    {
        next.random.observe = nullptr;
    }

    Session & session = next.session;
    session.savedProgress = encode(saved.progress);
    session.resourcePoints = saved.saveSlotRecord.resourcePoints;
    session.armyType = saved.saveSlotRecord.armyType;
    session.flags = std::bit_cast<int>(saved.saveSlotRecord.flags);
    session.resumed_loop = game.session.battle && game.session.restored;
    session.show_hint = !game.session.battle && ((saved.saveSlotRecord.flags & session_flag::quickBattle) != 0U) &&
                        ((game.session.regionCount != 0) || (game.nextUnitId != 0U));
    // Quick Battle inherits the current difficulty.
    session.difficulty = game.session.difficulty;
}

void discardStage(Game & staged)
{
    endSession(&staged);
}

// The original shows the values of a save that is too short in the menu.
void exposeSaveSlot(Game & game, std::span<const uint8_t> bytes)
{
    Reader reader = readerOf(bytes);
    const auto saveSlotRecord = decode<header_file::SlotRecord>(reader);

    if (saveSlotRecord && (saveSlotRecord->version == saveVersion) &&
        (reader.left < encode(header_file::CampaignRecord{}).size()) && !game.session.battle && !game.session.strategicMap)
    {
        game.session.resourcePoints = saveSlotRecord->resourcePoints;
        game.session.armyType = saveSlotRecord->armyType;
        game.session.flags = std::bit_cast<int>(saveSlotRecord->flags);
    }
}

std::expected<std::unique_ptr<Game>, LoadError>
stageGame(LoadLog & log, const Game & game, const SaveGame & saved, bool validating)
{
    if (auto checked = checkSave(saved); !checked)
    {
        return std::unexpected(std::move(checked.error()));
    }

    std::unique_ptr<Game> staged{new (std::nothrow) Game{}};

    if (!staged)
    {
        return std::unexpected(LoadError{.kind = LoadFailure::NoMemory, .detail = "no memory for the battle"});
    }

    initialiseStage(*staged, game, saved, validating);
    const auto destination = restoreSession(log, saved, staged->session, staged->random, staged->catalogue);

    if (destination && ((*destination == Destination::Battle) ? (saved.battle && restoreBattle(log, *saved.battle, *staged))
                                                              : openStrategicMap(staged.get(), false)))
    {
        return staged;
    }

    discardStage(*staged);
    return std::unexpected(log.error());
}

} // namespace

std::expected<void, LoadError> canLoad(const Game & game, const SaveGame & saved)
{
    LoadLog log;
    auto staged = stageGame(log, game, saved, true);

    if (!staged)
    {
        return std::unexpected(std::move(staged.error()));
    }

    discardStage(**staged);
    return {};
}

std::expected<Repairs, LoadError> restoreSaveSlot(Game & game, std::span<const uint8_t> bytes)
{
    const auto saved = decodeSave(bytes);

    if (!saved)
    {
        exposeSaveSlot(game, bytes);
        return std::unexpected(saved.error());
    }

    LoadLog log;

    if (const size_t used = encodeSave(*saved).size(); used < bytes.size())
    {
        log.repair("{} unknown bytes at the end", bytes.size() - used);
    }

    auto staged = stageGame(log, game, *saved, false);

    if (!staged)
    {
        return std::unexpected(std::move(staged.error()));
    }

    const std::unique_ptr<Game> next = std::move(*staged);

    const bool duringBattle = game.session.battle != nullptr;
    // Publish only after all resources are prepared, before binding timers to their permanent owners.
    endSession(&game);
    game.session = std::move(next->session);
    game.playMode = next->playMode;

    // The staged air strike unit pointed into the old unit array before the session move.
    if (game.session.battle && (game.session.battle->priorSelection >= 0))
    {
        game.session.battle->airStrikeUnit = &game.session.units.at(game.session.selected);
    }

    // As in the original, loading during a battle forgets the selected unit.
    if (duringBattle && game.session.battle && (game.session.battle->priorSelection < 0))
    {
        game.session.battle->noSelection = true;
    }

    if (game.session.strategicMap)
    {
        game.session.armies.front().roster.resourcePoints = game.editorResourcePoints;
    }

    game.random = next->random;
    game.nextUnitId += game.session.count;

    if (game.session.strategicMap)
    {
        game.screen = Screen::StrategicMap;
    }
    else
    {
        enterBattle(&game);
    }

    return log.repairs();
}

} // namespace save_io
