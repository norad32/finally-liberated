#include "io/save/header.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/session.hpp"
#include "fl/text.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace save_io
{

namespace
{

constexpr int sessionBytes = 0x8f7;
constexpr size_t tailBytes = sessionBytes - slot_rules::sessionHeaderBytes;
constexpr size_t targetOffset = (2 * sizeof(uint32_t)) + game_limits::unlockBytes;
constexpr size_t targetBytes = 3 + sizeof(uint16_t);

void writeSessionHeader(Writer * writer, const Session * session, bool quick)
{
    const Region * region = session->strategicMap ? &session->regions.at(session->enemyRegion) : battleRegion(*session);
    put32(writer, quick ? session->scenario : region->scenario);
    put32(writer, session->budget);
    put32(writer, session->side);
    put32(writer, session->battle ? session->flags | session_flag::tacticalSave : session->flags);

    if (session->forceCount != 0)
    {
        put32(writer, session->scenes_seen);
        put32(writer, session->scenes_requested);
        append(writer, session->unlocks.data(), sizeof session->unlocks);

        if (session->stage >= slot_rules::targetStage)
        {
            append(writer, session->targets.data(), sizeof session->targets);
            put16(writer, slot_rules::initialStrength);
        }
        else if (session->saved_session.p != nullptr)
        {
            append(writer, session->saved_session.remaining().subspan(targetOffset).data(), targetBytes);
        }
        else
        {
            for (int i = 0; i < 3; i++)
            {
                put8(writer, UINT8_MAX);
            }

            put16(writer, slot_rules::initialStrength);
        }

        put8(writer, session->stage);
        put8(writer, session->stage >= slot_rules::targetStage ? session->substep : UINT8_MAX);
        put8(writer, static_cast<uint8_t>(session->victory));
        put8(writer, static_cast<uint8_t>(session->no_leader));
        put16(writer, 0);
        std::array<char, game_limits::campaignPathBytes> path = {};

        if (session->campaign_path.front() != 0)
        {
            memcpy(path.data(), session->campaign_path.data(), sizeof path);
        }
        else if (session->saved_session.p != nullptr)
        {
            memcpy(path.data(), session->saved_session.remaining().last(path.size()).data(), sizeof path);
        }

        text::write(path, "mpp\\%s", region->map.data());
        append(writer, path.data(), sizeof path);
    }
    else if (session->saved_session.p != nullptr)
    {
        section(writer, session->saved_session);
    }
    else
    {
        append(writer, nullptr, targetOffset);
        const int unset = ((session->flags & session_flag::opening) != 0) ? 255 : 0;

        for (int i = 0; i < 3; i++)
        {
            put8(writer, unset);
        }

        put16(writer, slot_rules::initialStrength);
        put8(writer, 0);
        put8(writer, unset);
        append(writer, nullptr, 4);
        std::array<char, game_limits::campaignPathBytes> path = {};
        text::write(path, "mpp\\%s", quick ? session->quick_map.data() : region->map.data());
        append(writer, path.data(), sizeof path);
    }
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
    if (session.battle && (slot == 0))
    {
        /* Copy all 24 bytes, including the adjacent path and NewPlayer resource name after the
           terminator. */
        static constexpr auto autosave = std::to_array("AUTOSAVE\0sav\\0.dat\0NewPlayer");
        append(&writer, autosave.data(), record_size::titleBytes);
    }
    else
    {
        append(&writer, title, strlen(title));
        append(&writer, nullptr, record_size::titleBytes - strlen(title));
    }

    put32(&writer, saveVersion);
    put32(&writer, static_cast<uint32_t>(session.battle != nullptr));
    writeSessionHeader(&writer, &session, (session.flags & session_flag::quickBattle) != 0);
    put32(&writer, sharedTurn);
}

HeaderStatus readSlotHeader(Reader & reader, SlotHeader & header)
{
    take(&reader, record_size::titleBytes);
    const unsigned version = dword(&reader);
    const unsigned battleHint = dword(&reader);
    header.version = version;
    header.scenario = dword(&reader);
    header.budget = binary::signedDword(&reader);
    header.side = binary::signedDword(&reader);
    header.flags = binary::signedDword(&reader);

    const bool shortSession = !reader.failed && (reader.left < tailBytes) && (version == saveVersion);
    const uint8_t * tail = take(&reader, tailBytes);
    header.sharedTurn = dword(&reader);

    if (shortSession)
    {
        return HeaderStatus::ShortSession;
    }

    if (!reader.failed && (version != saveVersion))
    {
        return HeaderStatus::UnknownVersion;
    }

    if ((tail == nullptr) || (version != saveVersion) || (header.sharedTurn > 1U) || reader.failed ||
        !validBattleHint(header.flags, battleHint))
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
