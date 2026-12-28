#include "io/save/battle_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/header.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

namespace save_io
{

void writeBattleHeader(Writer & writer, const Session & session)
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
    write(writer, record);
}

namespace
{

constexpr int weaponBanks = 4;
constexpr uint32_t closedReview = 2;

bool validTurn(const Session & session, Phase phase, unsigned fields)
{
    if ((session.saved_bank >= weaponBanks) || (session.round < 1) ||
        (static_cast<unsigned>(session.turn) >= session.armies.size()) || (session.round > longestBattle + 1) || (fields > 1))
    {
        return false;
    }

    // Only the viewer can be in the middle of a turn.
    return (phase != Phase::Idle) || (session.turn == session.viewer);
}

bool validRegion(const Session & session, bool quick, int region)
{
    if (session.forceCount == 0)
    {
        return quick ? ((region >= 1) && (region <= board::fortress)) : region == session.enemyRegion;
    }

    return (region >= 0) && (region <= board::fortress);
}

} // namespace

std::optional<BattleHeader> readBattleHeader(SaveReader & reader, Session & session)
{
    const auto record = decode<battle_file::BattleRecord>(reader);

    if (!record)
    {
        return std::nullopt;
    }

    // Quick Battle rosters already name the humans. A campaign defender always moves second.
    const bool quick = (session.flags & session_flag::quickBattle) != 0;

    if (!quick)
    {
        setOnlyHuman(session, static_cast<int>((session.flags & session_flag::defense) != 0));
    }

    if ((record->viewer >= session.armies.size()) || !isHuman(session, static_cast<int>(record->viewer)))
    {
        return std::nullopt;
    }

    session.viewer = static_cast<int>(record->viewer);
    constexpr std::array saved = {Phase::Idle, Phase::PulsesActive, Phase::Withdrawing, Phase::Handover};

    if (!std::ranges::contains(saved, record->phase, [](Phase phase) { return unsigned{std::to_underlying(phase)}; }) ||
        (record->actionMode > 1U) || (record->unused != 0U))
    {
        return std::nullopt;
    }

    const auto phase = static_cast<Phase>(record->phase);
    session.actionMode = static_cast<int>(record->actionMode);

    while ((session.saved_bank < weaponBanks) && (record->bankMask != weapon_bank::mask(session.saved_bank)))
    {
        session.saved_bank++;
    }

    session.round = record->round;
    session.turn = record->turn;

    if (!validTurn(session, phase, record->forceFields) || !validRegion(session, quick, record->region))
    {
        return std::nullopt;
    }

    session.enemyRegion = record->region;

    if ((record->review > closedReview) || ((record->zoom != board::fullZoom) && (record->zoom != 4)))
    {
        return std::nullopt;
    }

    session.review = static_cast<int>(record->review);
    session.zoom = record->zoom;
    return BattleHeader{.phase = phase, .fields = record->forceFields, .quick = quick};
}

} // namespace save_io
