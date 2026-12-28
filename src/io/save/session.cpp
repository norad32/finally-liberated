#include "io/save/session.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/region.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/campaign_regiments.hpp"
#include "io/save/campaign_regions.hpp"
#include "io/save/campaign_turn.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include "io/save/load_log.hpp"
#include "io/save/roster.hpp"
#include "io/save/transfer_list.hpp"
#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>
#include <utility>

namespace save_io
{

namespace
{

bool restoreQuickBattle(LoadLog & log,
                        const QuickBattleRosters & players,
                        Session & session,
                        const Catalogue & catalogue,
                        unsigned scenario)
{
    constexpr unsigned quickBattleSave = session_flag::quickBattle | session_flag::tacticalSave;
    constexpr unsigned firstQuickBattle = 0x1000;
    constexpr unsigned pastQuickBattle = 0x5000;
    constexpr unsigned scenarioMask = 255U;
    const unsigned edge = scenario >> 8U & 15U;

    if ((session.flags != quickBattleSave) ||
        ((session.armyType != army_type::imperial) && (session.armyType != army_type::ork)))
    {
        return log.reject(LoadFailure::Damaged, "flags {:#x} with army type {}", session.flags, session.armyType);
    }

    if ((scenario < firstQuickBattle) || (scenario >= pastQuickBattle) || ((scenario & scenarioMask) != 0U) || (edge < 1) ||
        (edge > 4))
    {
        return log.reject(LoadFailure::Damaged, "scenario {:#x}", scenario);
    }

    if (!log.inRange("resource points", session.resourcePoints, 0, slot_rules::maxResourcePoints))
    {
        return false;
    }

    const auto stored = savedPath(session.savedProgress);
    const std::string_view path{stored.data()};
    constexpr std::string_view directory = "mpp\\";
    constexpr std::string_view extension = ".MPP";

    if (!path.starts_with(directory) || !path.ends_with(extension))
    {
        return log.reject(LoadFailure::Damaged, "map {}", path);
    }

    const auto name = path.substr(directory.size());

    if ((name.size() <= extension.size()) || (name.size() >= session.quick_battle_map.size()) ||
        (name.find_first_of("/\\:") != std::string_view::npos))
    {
        return log.reject(LoadFailure::Damaged, "map {}", path);
    }

    memcpy(session.quick_battle_map.data(), name.data(), name.size() + 1);
    session.scenario = static_cast<int>(scenario);
    return restoreQuickBattleRosters(log, players, session, catalogue);
}

bool restorePresetRegiment(const SavedCampaign & saved, Session & session, const Catalogue & catalogue, bool opening)
{
    if ((saved.regiments.size() != 1) || (saved.selectedRegiment != 0U))
    {
        return false;
    }

    const roster_file::RegimentRecord & regiment = saved.regiments.front().regiment;
    const auto bytes = encode(saved.regiments.front());
    Reader reader = readerOf(bytes);
    Regiment army{};

    if (!readRegiment(&reader, &army, &catalogue) || (army.detachmentCount != (opening ? 4 : 3)) ||
        (regiment.companyMask != 1) || std::cmp_not_equal(regiment.region, session.enemyRegion) ||
        !presetCards(&session, &catalogue))
    {
        return false;
    }

    session.armies.front().source = bytes;
    auto & roster = session.armies.front().roster;
    roster.mask = regiment.companyMask;
    memcpy(session.view.casualtyScreen.labels.data(), army.labels.data(), sizeof army.labels);
    memcpy(
        roster.companyCommander.front().data(), army.companyCommanders.front().data(), sizeof army.companyCommanders.front());
    memcpy(roster.detachmentCommanders.data(), army.detachmentCommanders.data(), sizeof army.detachmentCommanders);
    memcpy(roster.serial.data(), army.serial.data(), sizeof army.serial);

    for (int i = 0; i < army.detachmentCount; i++)
    {
        if ((army.keys.at(i) != session.armies.front().cards.at(i)->key) ||
            std::cmp_not_equal(army.detachmentSlots.at(i), session.armies.front().detachmentSlots.at(i)) ||
            std::cmp_not_equal(army.strength.at(i), session.armies.front().cards.at(i)->count))
        {
            return false;
        }
    }

    return restoreTransferList(saved, session, catalogue);
}

bool restorePreset(const SavedCampaign & saved,
                   Session & session,
                   Random & random,
                   const Catalogue & catalogue,
                   unsigned scenario)
{
    constexpr unsigned tutorialSave = session_flag::tutorial | session_flag::tacticalSave;
    constexpr int tutorialDifficulty = 50;
    constexpr int tutorialRegion = 39;
    const bool opening = session.flags == (session_flag::opening | session_flag::tacticalSave);

    if (opening ? (session.resourcePoints != 0)
                : ((session.flags != tutorialSave) || (session.difficulty != tutorialDifficulty)))
    {
        return false;
    }

    if ((session.armyType != army_type::imperial) || !restoreRegions(saved, session, random, catalogue))
    {
        return false;
    }

    session.enemyRegion = opening ? 0 : tutorialRegion;
    const Region & region = *battleRegion(session);
    const std::string_view map = opening ? "mpp\\INTRO1.MPP" : "mpp\\B_ARID1.MPP";

    if ((scenario != region.scenario) || (region.map.data() != map.substr(4)) ||
        (savedPath(session.savedProgress).data() != map))
    {
        return false;
    }

    session.scenario = static_cast<int>(scenario);
    return restorePresetRegiment(saved, session, catalogue, opening);
}

} // namespace

std::optional<SavedCampaign> captureCampaign(const Session & session)
{
    auto regions = captureCampaignRegions(session);
    auto regiments = captureCampaignRosters(session);

    if (!regions || !regiments)
    {
        return std::nullopt;
    }

    SavedCampaign saved{
        .difficulty = session.difficulty,
        .regionVersion = regionVersion,
        .regions = std::move(*regions),
        .regiments = std::move(*regiments),
        .selectedRegiment = static_cast<uint32_t>(session.campaignRegimentIndex),
    };
    return captureTransferList(session, saved) ? std::optional{std::move(saved)} : std::nullopt;
}

std::optional<Destination>
restoreSession(LoadLog & log, const SaveGame & saved, Session & session, Random & random, const Catalogue & catalogue)
{
    const unsigned scenario = saved.saveSlotRecord.scenario;
    session.restored = true;
    // Even Quick Battle initialises the transfer list, despite having no list payload or difficulty field.
    session.transferList.initialised = true;
    session.transferDetachments.initialised = true;

    if ((session.flags & session_flag::quickBattle) != 0)
    {
        if (!restoreQuickBattle(log, saved.players, session, catalogue, scenario))
        {
            log.reject(LoadFailure::Damaged, "the options or armies of the Quick Battle don't fit");
            return std::nullopt;
        }

        return Destination::Battle;
    }

    if (!saved.campaign)
    {
        return std::nullopt;
    }

    session.difficulty = saved.campaign->difficulty;
    constexpr unsigned regionalFlags = slot_rules::reinforcedFlag | session_flag::tacticalSave;

    if (((session.flags & ~regionalFlags) != 0) && (session.flags != slot_rules::defenceSave) &&
        (session.flags != slot_rules::reinforcedDefenceSave))
    {
        if (!restorePreset(*saved.campaign, session, random, catalogue, scenario))
        {
            log.reject(LoadFailure::Damaged, "the options or army of the preset battle don't fit");
            return std::nullopt;
        }

        return Destination::Battle;
    }

    if (!restoreProgress(session, saved.progress))
    {
        log.reject(LoadFailure::Damaged, "the difficulty or progress of the campaign doesn't fit");
        return std::nullopt;
    }

    if (!restoreCampaignRegions(log, *saved.campaign, session, random, catalogue) ||
        !restoreCampaignRegiments(log, *saved.campaign, session, catalogue))
    {
        log.reject(LoadFailure::Damaged, "the regions or armies of the campaign don't fit");
        return std::nullopt;
    }

    session.scenario = static_cast<int>(scenario);

    if ((session.flags & session_flag::tacticalSave) != 0)
    {
        return Destination::Battle;
    }

    restoreLastBattlefield(session, scenario);
    return Destination::StrategicMap;
}

} // namespace save_io
