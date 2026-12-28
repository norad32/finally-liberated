#include "io/save/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/io/save/moving_barrages.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "io/buildings.hpp"
#include "io/save/battle_header.hpp"
#include "io/save/battle_player.hpp"
#include "io/save/battle_unit.hpp"
#include "io/save/load_log.hpp"
#include "io/save/losses.hpp"
#include "io/save/objectives.hpp"
#include "io/save/selection.hpp"
#include <expected>
#include <optional>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

bool canSavePhase(const Session & session, int saveSlotNumber)
{
    const Battle & battle = *session.battle;
    const bool review = session.review != 0;

    if ((battle.recordedCount != battle.lossCount) || (session.turn < 1) ||
        (session.turn > longestBattle + static_cast<int>(review)) || (battle.shotCount != 0) ||
        ((battle.blastCount != 0) && (!review || (saveSlotNumber != 0))) || (battle.pushCount != 0) ||
        isMovingBarrageSpreading(battle))
    {
        return false;
    }

    return battle.activity.idle() || ((saveSlotNumber == 0) && (battle.activity.is(BattleActivity::Handover) ||
                                                                battle.activity.is(BattleActivity::MovingRoutedUnits) ||
                                                                battle.activity.is(BattleActivity::MovingBarrages)));
}

bool canSaveBattleState(const Session & session, int saveSlotNumber)
{
    if (((session.flags & session_flag::quickBattle) == 0) || (saveSlotNumber == 0))
    {
        return true;
    }

    return ((session.armyType == army_type::imperial) || (session.armyType == army_type::ork)) && hostile(session, 0, 1);
}

bool restoreOpponent(Session & session, const Catalogue & catalogue)
{
    Region & region = session.regions.at(session.enemyRegion);
    Reader mobile = readerOf(region.mobile);

    if (!region.mobile.empty() && !readRegiment(&mobile, &region.enemy, &catalogue))
    {
        return false;
    }

    return (session.campaignRegimentCount == 0) || (region.enemy.detachmentCount != 0);
}

bool restoreEntities(LoadLog & log, const SavedBattle & saved, Game & game, const BattleHeader & header)
{
    Session & session = game.session;
    Region & region = header.quickBattle ? session.quickBattleRegion : session.regions.at(session.enemyRegion);

    const char * map = header.quickBattle ? session.quick_battle_map.data() : region.map.data();

    if (!loadMap(game.root, map, session.map))
    {
        return log.reject(LoadFailure::ContentMissing, "cannot load the map {}", map);
    }

    if (!restoreBuildings(saved.buildings, session.map))
    {
        return log.reject(LoadFailure::Damaged, "the buildings don't fit the map");
    }

    if (!restoreObjectives(log, saved.objectives, session, region, header.quickBattle) ||
        !restorePlayers(log, saved.players, game))
    {
        return false;
    }

    if (session.count == 0)
    {
        return log.reject(LoadFailure::Damaged, "no units are left");
    }

    if (!restorePassengers(session))
    {
        return log.reject(LoadFailure::Damaged, "a passenger has no transport");
    }

    return true;
}

void prepareRestoredUnits(Session & session, Random & random)
{
    // Every load prepares the units once. Entering the controller adds a second pass;
    // a reload inside the battle loop returns directly to tactical play.
    for (int pass = 0; pass < (session.resumed_loop ? 1 : 2); pass++)
    {
        for (int i = 0; i < session.count; i++)
        {
            positionSquadMembers(session.units.at(i), CosmeticRandom{random});
        }
    }
}

// Only a hot-seat turn announcement survives entry. The current player and outgoing unit are saved separately.
void restoreHandover(Session & session, BattleActivity activity)
{
    if (isHotseat(session) && ((session.currentPlayer != session.viewer) || (activity == BattleActivity::Handover)))
    {
        session.battle->activity.handOver();
    }
}

} // namespace

std::expected<void, SaveError> canSaveBattle(const Session & session, int saveSlotNumber)
{
    if (!session.battle || !canSaveBattleState(session, saveSlotNumber))
    {
        return std::unexpected(SaveError{.kind = SaveFailure::Unsupported, .detail = "this battle can't be saved"});
    }

    if (!canSavePhase(session, saveSlotNumber))
    {
        return std::unexpected(SaveError{.kind = SaveFailure::Busy, .detail = "an action is still running"});
    }

    if (!canSaveUnits(session, saveSlotNumber))
    {
        return std::unexpected(
            SaveError{.kind = SaveFailure::Busy, .detail = "a unit is embarking, disembarking or in the air"});
    }

    return {};
}

std::optional<SavedBattle> captureBattle(const Session & session)
{
    auto players = capturePlayers(session);
    auto movingBarrages = captureMovingBarrages(*session.battle);

    if (!players || !movingBarrages)
    {
        return std::nullopt;
    }

    return SavedBattle{
        .battle = captureBattleHeader(session),
        .buildings = building_io::capture(session.map),
        .objectives = captureObjectives(session, *battleRegion(session)),
        .players = std::move(*players),
        .selection = captureSelection(session),
        .movingBarrages = std::move(*movingBarrages),
        .losses = captureLosses(*session.battle),
    };
}

bool restoreBattle(LoadLog & log, const SavedBattle & saved, Game & game)
{
    Session & session = game.session;
    const auto header = restoreBattleHeader(log, saved.battle, session);

    if (!header)
    {
        return false;
    }

    if (!restoreOpponent(session, game.catalogue))
    {
        return log.reject(LoadFailure::Damaged, "the enemy regiment doesn't fit");
    }

    if (!restoreEntities(log, saved, game, *header))
    {
        return false;
    }

    auto selection = restoreSelection(log, session, saved.selection.selected, header->activity);

    if (selection == SelectionStatus::Invalid)
    {
        return log.reject(LoadFailure::Damaged, "the selected unit doesn't exist");
    }

    if (!loadSessionResources(&game) || !prepareBattle(&game))
    {
        return log.reject(LoadFailure::ContentMissing, "cannot load the pictures of the battle");
    }

    selection = restoreAirStrike(log, session, saved.selection, selection);
    prepareRestoredUnits(session, game.random);

    if (!restoreMovingBarrages(game, saved.movingBarrages, header->activity))
    {
        return log.reject(LoadFailure::Damaged, "the moving barrages don't fit");
    }

    restoreLosses(log, session, saved.losses);
    session.battle->noSelection = selection == SelectionStatus::Empty;
    log.replace("deflector shields", saved.battle.deflectorShields, static_cast<int>(session.battle->deflectorShields));
    restoreHandover(session, header->activity);
    return true;
}

} // namespace save_io
