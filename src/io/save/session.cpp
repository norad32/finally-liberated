#include "io/save/session.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/header_file.hpp"
#include "fl/session.hpp"
#include "io/save/campaign_forces.hpp"
#include "io/save/campaign_regions.hpp"
#include "io/save/campaign_stage.hpp"
#include "io/save/format.hpp"
#include "io/save/header.hpp"
#include "io/save/reserves.hpp"
#include "io/save/roster.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <cstring>
#include <optional>
#include <string_view>
#include <utility>

namespace save_io
{

namespace
{

namespace reg = regiment_record;

bool readSkirmish(SaveReader & reader, Session & session, const Catalog & catalog, unsigned scenario)
{
    constexpr unsigned quickSave = session_flag::quickBattle | session_flag::tacticalSave;
    constexpr unsigned firstSkirmish = 0x1000;
    constexpr unsigned pastSkirmish = 0x5000;
    constexpr unsigned scenarioMask = 255U;
    const unsigned edge = scenario >> 8U & 15U;

    if ((session.flags != quickSave) || ((session.side != faction_id::imperial) && (session.side != faction_id::ork)) ||
        (static_cast<unsigned>(session.budget) > slot_rules::maxBudget) || (scenario < firstSkirmish) ||
        (scenario >= pastSkirmish) || ((scenario & scenarioMask) != 0U) || (edge < 1) || (edge > 4))
    {
        return false;
    }

    const auto stored = savedPath(session.saved_session);
    const std::string_view path{stored.data()};
    constexpr std::string_view directory = "mpp\\";
    constexpr std::string_view extension = ".MPP";

    if (!path.starts_with(directory) || !path.ends_with(extension))
    {
        return false;
    }

    const auto name = path.substr(directory.size());

    if ((name.size() <= extension.size()) || (name.size() >= session.quick_map.size()) ||
        (name.find_first_of("/\\:") != std::string_view::npos))
    {
        return false;
    }

    memcpy(session.quick_map.data(), name.data(), name.size() + 1);
    session.scenario = static_cast<int>(scenario);
    return readQuickRosters(reader, session, catalog);
}

bool readPresetRegiment(SaveReader & reader, Session & session, const Catalog & catalog, bool opening)
{
    if (dword(&reader) != 1)
    {
        return false;
    }

    const auto header = reader.remaining();
    Regiment army{};

    if (!readRegiment(&reader, &army, &catalog) || (army.detachmentCount != (opening ? 4 : 3)) ||
        (storage::at(header, reg::presence) != 1) ||
        std::cmp_not_equal(storage::at(header, reg::region), session.enemyRegion) || !presetCards(&session, &catalog))
    {
        return false;
    }

    // Resaves reuse the imported bytes, including padding after names.
    session.armies.front().source = Reader{.p = header.data(), .left = header.size() - reader.left};
    auto & roster = session.armies.front().roster;
    roster.mask = storage::at(header, reg::presence);
    memcpy(session.view.report.labels.data(), army.labels.data(), sizeof army.labels);
    memcpy(roster.leader.front().data(), army.leaders.front().data(), sizeof army.leaders.front());
    memcpy(roster.names.data(), army.names.data(), sizeof army.names);
    memcpy(roster.serial.data(), army.serial.data(), sizeof army.serial);

    for (int i = 0; i < army.detachmentCount; i++)
    {
        if ((army.keys.at(i) != session.armies.front().cards.at(i)->key) ||
            std::cmp_not_equal(army.slots.at(i), session.armies.front().slots.at(i)) ||
            std::cmp_not_equal(army.strength.at(i), session.armies.front().cards.at(i)->count))
        {
            return false;
        }
    }

    return readReserves(reader, session, catalog) && (dword(&reader) == 0U) && !reader.failed;
}

bool readPreset(SaveReader & reader, Session & session, Random & rng, const Catalog & catalog, unsigned scenario)
{
    constexpr unsigned tutorialSave = session_flag::tutorial | session_flag::tacticalSave;
    constexpr int tutorialDifficulty = 50;
    constexpr int tutorialRegion = 39;
    const bool opening = session.flags == (session_flag::opening | session_flag::tacticalSave);

    if (opening ? (session.budget != 0) : ((session.flags != tutorialSave) || (session.difficulty != tutorialDifficulty)))
    {
        return false;
    }

    if ((session.side != faction_id::imperial) || !readRegions(&reader, session.regions, &rng, &catalog))
    {
        return false;
    }

    session.regionCount = map_limits::regionCount;
    session.enemyRegion = opening ? 0 : tutorialRegion;
    const Region & region = *battleRegion(session);
    const std::string_view map = opening ? "mpp\\INTRO1.MPP" : "mpp\\B_ARID1.MPP";

    if ((scenario != region.scenario) || (region.map.data() != map.substr(4)) ||
        (savedPath(session.saved_session).data() != map))
    {
        return false;
    }

    session.scenario = static_cast<int>(scenario);
    return readPresetRegiment(reader, session, catalog, opening);
}

} // namespace

void writeSessionBody(Writer & writer, const Session & session)
{
    if ((session.flags & session_flag::quickBattle) != 0)
    {
        writeQuickRosters(writer, session);
        return;
    }

    put32(&writer, session.difficulty);
    writeCampaignRegions(writer, session);

    if (!writer.failed)
    {
        writeCampaignForces(writer, session);
    }
}

std::optional<Destination>
readSessionBody(SaveReader & reader, Session & session, Random & rng, const Catalog & catalog, unsigned scenario)
{
    session.restored = true;
    // Even Quick Battle initializes reserves, despite having no list payload or difficulty field.
    session.reserves.initialized = true;
    session.reserve_detachments.initialized = true;

    if ((session.flags & session_flag::quickBattle) != 0)
    {
        if (!readSkirmish(reader, session, catalog, scenario))
        {
            reader.reject(LoadFailure::Damaged, "the settings or armies of the Quick Battle don't fit");
            return std::nullopt;
        }

        return Destination::Battle;
    }

    session.difficulty = binary::signedDword(&reader);
    constexpr unsigned regionalFlags = slot_rules::reinforcedFlag | session_flag::tacticalSave;

    if (((session.flags & ~regionalFlags) != 0) && (session.flags != slot_rules::defenseSave) &&
        (session.flags != slot_rules::reinforcedDefenseSave))
    {
        if (!readPreset(reader, session, rng, catalog, scenario))
        {
            reader.reject(LoadFailure::Damaged, "the settings or army of the preset battle don't fit");
            return std::nullopt;
        }

        return Destination::Battle;
    }

    Reader saved = session.saved_session;
    const auto progress = decode<header_file::CampaignRecord>(saved);

    if (!progress || !restoreProgress(session, *progress))
    {
        reader.reject(LoadFailure::Damaged, "the difficulty or progress of the campaign doesn't fit");
        return std::nullopt;
    }

    if (!readCampaignRegions(reader, session, rng, catalog) || !readCampaignForces(reader, session, catalog))
    {
        reader.reject(LoadFailure::Damaged, "the regions or armies of the campaign don't fit");
        return std::nullopt;
    }

    session.scenario = static_cast<int>(scenario);

    // A battle has its own record of the region.
    if ((session.flags & session_flag::tacticalSave) != 0)
    {
        return Destination::Battle;
    }

    restoreLastBattlefield(session, scenario);
    return Destination::StrategicMap;
}

} // namespace save_io
