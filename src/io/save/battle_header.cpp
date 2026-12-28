#include "io/save/battle_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalog.hpp"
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
    record.phase = session.battle->phase.code();
    record.actionMode = session.actionMode;
    record.bankMask = weapon_bank::mask(session.battle->bank);
    record.round = session.round;
    record.turn = session.turn;
    record.forceFields = static_cast<uint32_t>(session.battle->forceFields);
    record.region = session.enemyRegion;
    record.review = session.review;
    record.zoom = session.zoom;
    return record;
}

namespace
{

constexpr int weaponBanks = 4;
constexpr uint32_t closedReview = 2;

bool validTurn(LoadLog & log, const Session & session, const battle_file::BattleRecord & record)
{
    if (session.saved_bank >= weaponBanks)
    {
        return log.reject(LoadFailure::Damaged, "weapon mask {:#x}", record.bankMask);
    }

    // Only the viewer can be in the middle of a turn.
    return log.inRange("round", session.round, 1, longestBattle + 1) &&
           log.inRange("turn", session.turn, 0, std::ssize(session.armies) - 1) &&
           ((record.phase != std::to_underlying(Phase::Idle)) || log.expect("turn", session.turn, session.viewer));
}

bool validRegion(LoadLog & log, const Session & session, bool quick, int region)
{
    if ((session.forceCount == 0) && !quick)
    {
        return log.expect("region", region, session.enemyRegion);
    }

    return log.inRange("region", region, quick ? 1 : 0, board::fortress);
}

} // namespace

std::optional<BattleHeader> restoreBattleHeader(LoadLog & log, const battle_file::BattleRecord & record, Session & session)
{
    // Quick Battle rosters already name the humans. A campaign defender always moves second.
    const bool quick = (session.flags & session_flag::quickBattle) != 0;

    if (!quick)
    {
        setOnlyHuman(session, static_cast<int>((session.flags & session_flag::defense) != 0));
    }

    if ((record.viewer >= session.armies.size()) || !isHuman(session, static_cast<int>(record.viewer)))
    {
        log.reject(LoadFailure::Damaged, "army {} isn't played by a human", int64_t{record.viewer} + 1);
        return std::nullopt;
    }

    session.viewer = static_cast<int>(record.viewer);
    constexpr std::array saved = {Phase::Idle, Phase::PulsesActive, Phase::Withdrawing, Phase::Handover};

    if (!std::ranges::contains(saved, record.phase, [](Phase phase) { return unsigned{std::to_underlying(phase)}; }))
    {
        log.reject(LoadFailure::Damaged, "phase {}", record.phase);
        return std::nullopt;
    }

    if (!log.inRange("action mode", record.actionMode, 0, 1) || !log.expect("unused value", record.unused, 0))
    {
        return std::nullopt;
    }

    const auto phase = static_cast<Phase>(record.phase);
    session.actionMode = static_cast<int>(record.actionMode);

    while ((session.saved_bank < weaponBanks) && (record.bankMask != weapon_bank::mask(session.saved_bank)))
    {
        session.saved_bank++;
    }

    session.round = record.round;
    session.turn = record.turn;

    if (!validTurn(log, session, record) || !validRegion(log, session, quick, record.region))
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
    return BattleHeader{.phase = phase, .quick = quick};
}

} // namespace save_io
