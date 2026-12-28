#include "io/save/header.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/session.hpp"
#include "fl/text.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace save_io
{

namespace
{

constexpr int sessionBytes = 0x8f7;
constexpr size_t tailBytes = sessionBytes - slot_rules::sessionHeaderBytes;

header_file::CampaignRecord newRecord(const Session & session)
{
    header_file::CampaignRecord record;
    const uint8_t unset = (session.forceCount != 0) || ((session.flags & session_flag::opening) != 0) ? UINT8_MAX : 0;
    record.targets.fill(unset);
    record.strength = slot_rules::initialStrength;
    record.substep = unset;
    return record;
}

void writeSession(Writer & writer, const Session & session, bool quick)
{
    if ((session.forceCount == 0) && (session.saved_session.p != nullptr))
    {
        section(&writer, session.saved_session);
        return;
    }

    const Region & region = session.strategicMap ? session.regions.at(session.enemyRegion) : *battleRegion(session);
    Reader saved = session.saved_session;
    auto record = decode<header_file::CampaignRecord>(saved).value_or(newRecord(session));

    if (session.forceCount != 0)
    {
        record.scenesSeen = session.scenes_seen;
        record.scenesRequested = session.scenes_requested;
        record.unlocks = session.unlocks;
        const bool defending = session.stage >= slot_rules::targetStage;

        if (defending)
        {
            record.targets = session.targets;
            record.strength = slot_rules::initialStrength;
        }

        record.stage = session.stage;
        record.substep = defending ? session.substep : UINT8_MAX;
        record.victory = static_cast<uint8_t>(session.victory);
        record.noLeader = static_cast<uint8_t>(session.no_leader);
        record.unused = 0;

        if (session.campaign_path.front() != 0)
        {
            record.map = session.campaign_path;
        }
    }

    text::write(record.map, "mpp\\%s", quick ? session.quick_map.data() : region.map.data());
    write(writer, record);
}

bool validBattleHint(int flags, unsigned battleHint)
{
    if ((flags == 0) || (flags == slot_rules::reinforced))
    {
        return battleHint == 0U;
    }

    if ((flags == 4) || (flags == slot_rules::reinforcedSave) || (flags == slot_rules::defenseSave) ||
        (flags == slot_rules::reinforcedDefenseSave))
    {
        return battleHint == 1U;
    }

    return true;
}

} // namespace

void writeSlotHeader(Writer & writer, const Session & session, const char * title, int slot, int sharedTurn)
{
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const Region & region = session.strategicMap ? session.regions.at(session.enemyRegion) : *battleRegion(session);
    header_file::SlotRecord record;

    if (session.battle && (slot == 0))
    {
        /* Copy all 24 bytes, including the adjacent path and NewPlayer resource name after the
           terminator. */
        static constexpr auto autosave = std::to_array("AUTOSAVE\0sav\\0.dat\0NewPlayer");
        std::copy_n(autosave.begin(), record.title.size(), record.title.begin());
    }
    else
    {
        std::ranges::copy(std::string_view{title}, record.title.begin());
    }

    record.version = saveVersion;
    record.battle = static_cast<uint32_t>(session.battle != nullptr);
    record.scenario = quick ? session.scenario : region.scenario;
    record.budget = session.budget;
    record.side = session.side;
    record.flags = session.battle ? session.flags | session_flag::tacticalSave : session.flags;

    write(writer, record);
    writeSession(writer, session, quick);
    put32(&writer, sharedTurn);
}

HeaderStatus readSlotHeader(Reader & reader, SlotHeader & header)
{
    const auto slot = decode<header_file::SlotRecord>(reader);

    if (!slot)
    {
        return HeaderStatus::Invalid;
    }

    header.version = slot->version;
    header.scenario = slot->scenario;
    header.budget = slot->budget;
    header.side = slot->side;
    header.flags = std::bit_cast<int>(slot->flags);
    const bool shortSession = reader.left < tailBytes;
    const uint8_t * tail = take(&reader, tailBytes);
    header.sharedTurn = dword(&reader);

    if (slot->version != saveVersion)
    {
        return HeaderStatus::UnknownVersion;
    }

    if (shortSession)
    {
        return HeaderStatus::ShortSession;
    }

    if ((header.sharedTurn > 1U) || reader.failed || !validBattleHint(header.flags, slot->battle))
    {
        return HeaderStatus::Invalid;
    }

    header.savedSession = Reader{.p = tail, .left = tailBytes, .failed = false};
    return HeaderStatus::Complete;
}

MapPath savedPath(Reader session)
{
    if (session.left < game_limits::campaignPathBytes)
    {
        return {};
    }

    return text::field<game_limits::campaignPathBytes>(std::span{session.p, session.left}.last(game_limits::campaignPathBytes));
}

} // namespace save_io
