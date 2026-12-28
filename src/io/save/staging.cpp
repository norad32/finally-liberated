#include "io/save/staging.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/battle.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/session.hpp"
#include <expected>
#include <memory>
#include <new>
#include <utility>

namespace save_io
{

namespace
{

void initializeStage(Game & next, const Game & game, File file, const SlotHeader & header, bool validating)
{
    next.root = game.root;
    next.sharedTurn = static_cast<int>(header.sharedTurn);
    next.font = Asset::borrow(game.font.asFile());
    next.x = game.x;
    next.y = game.y;
    next.pointer_moved = game.pointer_moved;
    static_cast<Catalog &>(next.catalog) = game.catalog.asCatalog();
    next.extra_clock_env = game.extra_clock_env;
    next.nextUnitId = game.nextUnitId;
    next.rng = game.rng;

    // The preflight's construction draws are not part of the running session's event stream.
    if (validating)
    {
        next.rng.observe = nullptr;
    }

    Session & session = next.session;
    session.regionFile = Asset::borrow(file);
    session.saved_session = header.savedSession;
    session.budget = header.budget;
    session.side = header.side;
    session.flags = header.flags;
    session.resumed_loop = game.session.battle && game.session.restored;
    session.show_hint = !game.session.battle && (binary::masked(header.flags, session_flag::quickBattle) != 0) &&
                        ((game.session.regionCount != 0) || (game.nextUnitId != 0U));
    // Quick Battle inherits the current difficulty.
    session.difficulty = game.session.difficulty;
}

void discardStage(Game & staged)
{
    staged.session.regionFile = {};
    endSession(&staged);
}

std::expected<std::unique_ptr<Game>, LoadError> stageSlot(Game & game, File file, bool validating)
{
    SaveReader reader{file};
    SlotHeader header;
    const auto status = readSlotHeader(reader, header);

    // A short Win32 load exposes the prefix at the menu, but never overwrites an active game.
    if ((status == HeaderStatus::ShortSession) && !game.session.battle && !game.session.strategicMap)
    {
        game.session.budget = header.budget;
        game.session.side = header.side;
        game.session.flags = header.flags;
    }

    if (status == HeaderStatus::UnknownVersion)
    {
        reader.reject(LoadFailure::UnknownVersion, "version {} instead of {}", header.version, saveVersion);
        return std::unexpected(reader.error());
    }

    if (status != HeaderStatus::Complete)
    {
        reader.reject(LoadFailure::Damaged, "the header doesn't fit");
        return std::unexpected(reader.error());
    }

    std::unique_ptr<Game> staged{new (std::nothrow) Game{}};

    if (!staged)
    {
        return std::unexpected(LoadError{.kind = LoadFailure::NoMemory, .detail = "no memory for the battle"});
    }

    initializeStage(*staged, game, file, header, validating);
    const auto destination = readSessionBody(reader, staged->session, staged->rng, staged->catalog, header.scenario);

    if (destination &&
        ((*destination == Destination::Battle) ? restoreBattle(reader, *staged) : openStrategicMap(staged.get(), false)))
    {
        return staged;
    }

    discardStage(*staged);
    return std::unexpected(reader.error());
}

} // namespace

std::expected<void, LoadError> validateSlot(Game & game, File contents, int slot)
{
    // A friendly move can separate a regiment from its last battlefield.
    // Manual handover saves also need selection and pose validation.
    const Session & session = game.session;
    const bool checkBattle =
        session.battle &&
        (isHotseat(session) || ((session.forceCount != 0) && (((session.flags & session_flag::defense) != 0) ||
                                                              ((session.flags & slot_rules::reinforcedFlag) == 0))));

    if ((slot == 0) || (!checkBattle && !session.strategicMap))
    {
        return {};
    }

    auto staged = stageSlot(game, contents, true);

    if (!staged)
    {
        return std::unexpected(std::move(staged.error()));
    }

    discardStage(**staged);
    return {};
}

std::expected<void, LoadError> restoreSlot(Game & game, Asset file)
{
    auto staged = stageSlot(game, file.asFile(), false);

    if (!staged)
    {
        return std::unexpected(std::move(staged.error()));
    }

    const std::unique_ptr<Game> next = std::move(*staged);

    const bool duringBattle = game.session.battle != nullptr;
    // Publish only after all resources are prepared, before binding timers to their permanent owners.
    endSession(&game);
    next->session.regionFile = std::move(file);
    game.session = std::move(next->session);
    game.sharedTurn = next->sharedTurn;

    // The staged sortie pointed into the old unit array before the session move.
    if (game.session.battle && (game.session.battle->priorSelection >= 0))
    {
        game.session.battle->sortie = &game.session.units.at(game.session.selected);
    }

    // As in the original, loading during a battle forgets the selected unit.
    if (duringBattle && game.session.battle && (game.session.battle->priorSelection < 0))
    {
        game.session.battle->noSelection = true;
    }

    if (game.session.strategicMap)
    {
        game.session.armies.front().roster.budget = game.editor_points;
    }

    game.rng = next->rng;
    game.nextUnitId += game.session.count;

    if (game.session.strategicMap)
    {
        game.screen = Screen::StrategicMap;
    }
    else
    {
        enterBattle(&game);
    }

    return {};
}

} // namespace save_io
