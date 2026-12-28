#include "io/save/header.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/session.hpp"
#include "fl/text.hpp"
#include "io/save/format.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace save_io
{

namespace
{

header_file::CampaignRecord newRecord(const Session & session)
{
    header_file::CampaignRecord record;
    const uint8_t unset =
        (session.campaignRegimentCount != 0) || ((session.flags & session_flag::opening) != 0) ? UINT8_MAX : 0;
    record.targets.fill(unset);
    record.strength = slot_rules::initialStrength;
    record.substep = unset;
    return record;
}

} // namespace

header_file::CampaignRecord captureProgress(const Session & session)
{
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const Region & region = session.strategicMap ? session.regions.at(session.enemyRegion) : *battleRegion(session);
    Reader saved = readerOf(session.savedProgress);
    const auto imported = decode<header_file::CampaignRecord>(saved);

    if (imported && (session.campaignRegimentCount == 0))
    {
        return *imported;
    }

    auto record = imported.value_or(newRecord(session));

    if (session.campaignRegimentCount != 0)
    {
        record.scenesSeen = session.scenes_seen;
        record.scenesRequested = session.scenes_requested;
        record.unlocks = session.unlocks;
        const bool defending = session.campaignTurn >= slot_rules::targetCampaignTurn;

        if (defending)
        {
            record.targets = session.targets;
            record.strength = slot_rules::initialStrength;
        }

        record.campaignTurn = session.campaignTurn;
        record.substep = defending ? session.substep : UINT8_MAX;
        record.victory = static_cast<uint8_t>(session.victory);
        record.noCompanyCommander = static_cast<uint8_t>(session.noCompanyCommander);
        record.unused = 0;

        if (session.campaign_path.front() != 0)
        {
            record.map = session.campaign_path;
        }
    }

    text::write(record.map, "mpp\\%s", quickBattle ? session.quick_battle_map.data() : region.map.data());
    return record;
}

bool isValidHint(int flags, unsigned battleHint)
{
    if ((flags == 0) || (flags == slot_rules::reinforced))
    {
        return battleHint == 0U;
    }

    if ((flags == 4) || (flags == slot_rules::reinforcedSave) || (flags == slot_rules::defenceSave) ||
        (flags == slot_rules::reinforcedDefenceSave))
    {
        return battleHint == 1U;
    }

    return true;
}

header_file::SlotRecord captureSaveSlot(const Session & session, const char * title, int saveSlotNumber)
{
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const Region & region = session.strategicMap ? session.regions.at(session.enemyRegion) : *battleRegion(session);
    header_file::SlotRecord record;

    if (session.battle && (saveSlotNumber == 0))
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
    record.scenario = quickBattle ? session.scenario : region.scenario;
    record.resourcePoints = session.resourcePoints;
    record.armyType = session.armyType;
    record.flags = session.battle ? session.flags | session_flag::tacticalSave : session.flags;

    return record;
}

MapPath savedPath(std::span<const uint8_t> progress)
{
    if (progress.size() < game_limits::campaignPathBytes)
    {
        return {};
    }

    return text::field<game_limits::campaignPathBytes>(progress.last(game_limits::campaignPathBytes));
}

} // namespace save_io
