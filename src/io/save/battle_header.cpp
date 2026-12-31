#include "io/save/battle_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace save_io
{

battle_file::BattleRecord captureBattleHeader(const Session & session)
{
    battle_file::BattleRecord record;
    record.viewer = session.viewer;
    record.activity = session.battle->activity.code();
    record.detachmentActivated = session.detachmentActivated;
    record.bankMask = weapon_bank::mask(session.battle->bank);
    record.turn = session.turn;
    record.currentPlayer = session.currentPlayer;
    record.deflectorShields = static_cast<uint32_t>(session.battle->deflectorShields);
    record.region = session.enemyRegion;
    record.review = session.review;
    record.zoom = session.zoom;
    return record;
}

namespace
{

constexpr int weaponBanks = 4;
constexpr uint32_t closedReview = 2;

bool validCurrentPlayer(LoadLog & log, const Session & session, const battle_file::BattleRecord & record)
{
    if (session.saved_bank >= weaponBanks)
    {
        return log.reject(LoadFailure::Damaged, "weapon mask {:#x}", record.bankMask);
    }

    return log.inRange("turn", session.turn, 1, longestBattle + 1) &&
           log.inRange("current player", session.currentPlayer, 0, std::ssize(session.armies) - 1) &&
           ((record.activity != std::to_underlying(BattleActivity::Idle)) ||
            log.expect("current player", session.currentPlayer, session.viewer));
}

bool validRegion(LoadLog & log, const Session & session, bool quickBattle, int region)
{
    if ((session.campaignRegimentCount == 0) && !quickBattle)
    {
        return log.expect("region", region, session.enemyRegion);
    }

    return log.inRange("region", region, quickBattle ? 1 : 0, board::fortress);
}

} // namespace

std::optional<BattleHeader> restoreBattleHeader(LoadLog & log, const battle_file::BattleRecord & record, Session & session)
{
    // Quick Battle rosters already name the humans. A campaign defender always moves second.
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;

    if (!quickBattle)
    {
        setOnlyHuman(session, static_cast<int>((session.flags & session_flag::defence) != 0));
    }

    if ((record.viewer >= session.armies.size()) || !isHuman(session, static_cast<int>(record.viewer)))
    {
        log.reject(LoadFailure::Damaged, "army {} isn't played by a human", int64_t{record.viewer} + 1);
        return std::nullopt;
    }

    session.viewer = static_cast<int>(record.viewer);
    constexpr std::array saved = {
        BattleActivity::Idle,
        BattleActivity::MovingBarrages,
        BattleActivity::MovingRoutedUnits,
        BattleActivity::Handover,
    };

    if (!std::ranges::contains(
            saved, record.activity, [](BattleActivity activity) { return unsigned{std::to_underlying(activity)}; }))
    {
        log.reject(LoadFailure::Damaged, "battle activity {}", record.activity);
        return std::nullopt;
    }

    if (!log.inRange("detachment activation flag", record.detachmentActivated, 0, 1) ||
        !log.expect("unused value", record.unused, 0))
    {
        return std::nullopt;
    }

    const auto activity = static_cast<BattleActivity>(record.activity);
    session.detachmentActivated = static_cast<int>(record.detachmentActivated);

    while ((session.saved_bank < weaponBanks) && (record.bankMask != weapon_bank::mask(session.saved_bank)))
    {
        session.saved_bank++;
    }

    session.turn = record.turn;
    session.currentPlayer = record.currentPlayer;

    if (!validCurrentPlayer(log, session, record) || !validRegion(log, session, quickBattle, record.region))
    {
        return std::nullopt;
    }

    session.enemyRegion = record.region;

    if ((record.zoom != board::fullZoom) && (record.zoom != 4))
    {
        log.reject(LoadFailure::Damaged, "zoom {}", record.zoom);
        return std::nullopt;
    }

    if (!log.inRange("review", record.review, 0, closedReview))
    {
        return std::nullopt;
    }

    session.review = static_cast<int>(record.review);
    session.zoom = record.zoom;
    return BattleHeader{.activity = activity, .quickBattle = quickBattle};
}

} // namespace save_io
