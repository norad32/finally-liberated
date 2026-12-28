#include "io/save/battle_header.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace save_io
{

void writeBattleHeader(Writer & writer, const Session & session)
{
    put32(&writer, session.viewer);
    put32(&writer, session.battle->phase.code());
    put32(&writer, session.actionMode);
    put32(&writer, 0);
    put32(&writer, weapon_bank::mask(session.battle->bank));
    put32(&writer, session.round);
    put32(&writer, session.turn);
    put32(&writer, static_cast<uint32_t>(session.battle->forceFields));
    put32(&writer, session.enemyRegion);
    put32(&writer, session.review);
    put32(&writer, session.zoom);
}

// Points end combat. Bound the work of importing a long offensive: shield
// repair can roll once per elapsed round per shield. The review is numbered
// separately on return to side zero.
int combatRoundLimit(const Session & session, bool regionalAutosave)
{
    constexpr int longestBattle = 4096;
    constexpr int siegeRounds = 16;
    constexpr int openingRounds = 15;
    constexpr int tutorialRounds = 11;

    if ((session.flags & session_flag::quickBattle) != 0)
    {
        return longestBattle;
    }

    if ((session.forceCount != 0) && ((session.flags & ~session_flag::tacticalSave) == 0) && (session.stage >= 1) &&
        (session.stage <= slot_rules::defenseStage))
    {
        return longestBattle;
    }

    if (regionalAutosave || ((session.forceCount == 1) && (session.stage == 0U) &&
                             ((session.flags == session_flag::tacticalSave) || (session.enemyRegion == board::fortress))))
    {
        return siegeRounds;
    }

    return (session.forceCount != 0) || ((session.flags & session_flag::opening) != 0) ? openingRounds : tutorialRounds;
}

namespace
{

constexpr int weaponBanks = 4;

bool validTurn(const Session & session, Phase phase, unsigned fields, bool shared)
{
    if ((session.saved_bank >= weaponBanks) || (session.round < 1) ||
        (static_cast<unsigned>(session.turn) >= session.armies.size()) ||
        (!shared && (session.turn == 0) && (session.round == 1) && (phase != Phase::Idle)) || (fields > 1))
    {
        return false;
    }

    // Only the viewer can be in the middle of a turn.
    return (phase != Phase::Idle) || (session.turn == session.viewer);
}

bool validBattleMap(const Session & session, bool quick, int regionId)
{
    const bool march =
        (session.forceCount == 1) && (session.stage == 0U) && ((session.flags & slot_rules::reinforcedFlag) == 0);
    const bool offensiveBattle = (session.flags == session_flag::tacticalSave) && (session.stage >= 1) &&
                                 (session.stage <= slot_rules::lastOffensiveStage);

    if (!march && !offensiveBattle)
    {
        return quick ? ((regionId >= 1) && (regionId <= board::fortress)) : regionId == session.enemyRegion;
    }

    // Several regions share an MPP. The header identifies the battlefield
    // independently of the regiment's home.
    if ((regionId < 1) || (regionId > board::fortress))
    {
        return false;
    }

    const Region & field = session.regions.at(regionId);
    const Region & home = session.regions.at(session.armies.front().roster.region);
    const bool adjacent = std::ranges::contains(home.neighbors, regionId);
    const auto stored = savedPath(session.saved_session);
    const std::string_view path{stored.data()};
    return adjacent && (field.enemy.detachmentCount != 0) && (!offensiveBattle || (field.retainedCount == 1)) &&
           std::cmp_equal(field.scenario, session.scenario) && (path.size() >= 4) && (path.substr(4) == field.map.data());
}

bool validReview(const Session & session, unsigned review)
{
    if ((review > 1) || ((review != 0U) && !isHotseat(session) && ((session.turn != session.viewer) || (session.round < 2))))
    {
        return false;
    }

    return session.round <= combatRoundLimit(session, false) + static_cast<int>((session.forceCount != 0) && (review != 0U));
}

} // namespace

std::optional<BattleHeader> readBattleHeader(SaveReader & reader, Session & session, bool shared)
{
    const unsigned viewer = dword(&reader);
    // Quick Battle rosters already name the humans. A campaign defender always moves second.
    const bool quick = (session.flags & session_flag::quickBattle) != 0;

    if (!quick)
    {
        setOnlyHuman(session, static_cast<int>((session.flags & session_flag::defense) != 0));
    }

    if ((viewer >= session.armies.size()) || !isHuman(session, static_cast<int>(viewer)))
    {
        return std::nullopt;
    }

    session.viewer = static_cast<int>(viewer);
    const unsigned number = dword(&reader);
    constexpr std::array saved = {Phase::Idle, Phase::PulsesActive, Phase::Withdrawing, Phase::Handover};

    if (!std::ranges::contains(saved, number, [](Phase phase) { return unsigned{std::to_underlying(phase)}; }))
    {
        return std::nullopt;
    }

    const auto phase = static_cast<Phase>(number);

    session.actionMode = binary::signedDword(&reader);

    if ((static_cast<unsigned>(session.actionMode) > 1) || (dword(&reader) != 0U))
    {
        return std::nullopt;
    }

    const unsigned mask = dword(&reader);

    while ((session.saved_bank < weaponBanks) && (mask != weapon_bank::mask(session.saved_bank)))
    {
        session.saved_bank++;
    }

    session.round = binary::signedDword(&reader);
    session.turn = binary::signedDword(&reader);
    const unsigned fields = dword(&reader);

    if (!validTurn(session, phase, fields, shared))
    {
        return std::nullopt;
    }

    const int regionId = binary::signedDword(&reader);

    if (!validBattleMap(session, quick, regionId))
    {
        return std::nullopt;
    }

    session.enemyRegion = regionId;
    const unsigned review = dword(&reader);

    if (!validReview(session, review))
    {
        return std::nullopt;
    }

    session.review = static_cast<int>(review);
    // A short high word can still leave a valid zoom. Preserve the sticky
    // read error for the structure list after map loading.
    session.zoom = binary::signedDword(&reader);

    if ((session.zoom != board::fullZoom) && (session.zoom != 4))
    {
        return std::nullopt;
    }

    return BattleHeader{.phase = phase, .fields = fields, .quick = quick};
}

} // namespace save_io
