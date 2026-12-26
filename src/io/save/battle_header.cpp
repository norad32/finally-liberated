#include "io/save/battle_header.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace save_io
{

void writeBattleHeader(Writer & writer, const MatchState & match)
{
    put32(&writer, match.owner);
    put32(&writer, match.battle->pending);
    put32(&writer, match.action_mode);
    put32(&writer, 0);
    put32(&writer, weapon_bank::mask(match.battle->bank));
    put32(&writer, match.round);
    put32(&writer, match.turn);
    put32(&writer, static_cast<uint32_t>(match.battle->fields));
    put32(&writer, match.enemy_region);
    put32(&writer, match.review);
    put32(&writer, match.zoom);
}

// Points end combat. Bound the work of importing a long offensive: shield
// repair can roll once per elapsed round per shield. The review is numbered
// separately on return to side zero.
int combatRoundLimit(const MatchState & match, bool regionalAutosave)
{
    constexpr int campaignRounds = 4096;
    constexpr int siegeRounds = 16;
    constexpr int openingRounds = 15;
    constexpr int trainingRounds = 11;

    if ((match.force_count != 0) && ((match.flags & ~match_flag::tacticalSave) == 0) && (match.stage >= 1) &&
        (match.stage <= slot_rules::defenseStage))
    {
        return campaignRounds;
    }

    if (regionalAutosave || ((match.force_count == 1) && (match.stage == 0U) &&
                             ((match.flags == match_flag::tacticalSave) || (match.enemy_region == board::fortress))))
    {
        return siegeRounds;
    }

    return (match.force_count != 0) || ((match.flags & match_flag::opening) != 0) ? openingRounds : trainingRounds;
}

namespace
{

constexpr int weaponBanks = 4;

bool validTurn(const MatchState & match, unsigned pending, unsigned fields, bool shared)
{
    if ((match.saved_bank >= weaponBanks) || (match.round < 1) || (static_cast<unsigned>(match.turn) > 1) ||
        (!isHuman(match, match.turn) && (pending == field_action::idle)) ||
        (!shared && (match.turn == 0) && (match.round == 1) && (pending != field_action::idle)) || (fields > 1))
    {
        return false;
    }

    // If the other player already passed, a shared round can restart on
    // the outgoing viewer's side. The new round still shows a player card.
    const bool sameViewer = shared && (match.round > 1) && (match.turn == 0) && (pending == field_action::handover);
    return !isHotseat(match) || sameViewer || ((pending == field_action::idle) == (match.turn == match.owner));
}

bool validBattleMap(const Session & session, bool quick, int regionId)
{
    const bool march =
        (session.force_count == 1) && (session.stage == 0U) && ((session.flags & slot_rules::reinforcedFlag) == 0);
    const bool offensiveBattle = (session.flags == match_flag::tacticalSave) && (session.stage >= 1) &&
                                 (session.stage <= slot_rules::lastOffensiveStage);

    if (!march && !offensiveBattle)
    {
        return quick ? ((regionId >= 1) && (regionId <= board::fortress)) : regionId == session.enemy_region;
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
    return adjacent && (field.enemy.detachmentCount != 0) && (!offensiveBattle || (field.retained_count == 1)) &&
           std::cmp_equal(field.scenario, session.scenario) && (path.size() >= 4) && (path.substr(4) == field.map.data());
}

bool validReview(const MatchState & match, unsigned review)
{
    if ((review > 1) || ((review != 0U) && !isHotseat(match) && ((match.turn != match.owner) || (match.round < 2))))
    {
        return false;
    }

    return match.round <= combatRoundLimit(match, false) + static_cast<int>((match.force_count != 0) && (review != 0U));
}

} // namespace

std::optional<BattleHeader> readBattleHeader(Reader & reader, Session & session, bool shared)
{
    const unsigned viewer = dword(&reader);
    // Quick Battle rosters already name the humans. A campaign defender always moves second.
    const bool quick = (session.flags & match_flag::quickBattle) != 0;

    if (!quick)
    {
        setOnlyHuman(session, static_cast<int>((session.flags & match_flag::defense) != 0));
    }

    if ((viewer > 1) || !isHuman(session, static_cast<int>(viewer)))
    {
        return std::nullopt;
    }

    session.owner = static_cast<int>(viewer);
    const unsigned pending = dword(&reader);

    if ((pending != field_action::idle) && (pending != field_action::withdraw) && (pending != field_action::handover) &&
        (pending != field_action::turnEffects))
    {
        return std::nullopt;
    }

    session.action_mode = binary::signedDword(&reader);

    if ((static_cast<unsigned>(session.action_mode) > 1) || (dword(&reader) != 0U))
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

    if (!validTurn(session, pending, fields, shared))
    {
        return std::nullopt;
    }

    const int regionId = binary::signedDword(&reader);

    if (!validBattleMap(session, quick, regionId))
    {
        return std::nullopt;
    }

    session.enemy_region = regionId;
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

    return BattleHeader{.pending = pending, .fields = fields, .quick = quick};
}

} // namespace save_io
