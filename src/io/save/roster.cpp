#include "io/save/roster.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/session.hpp"
#include "io/save/roster_company.hpp"
#include "io/save/roster_detachment.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace save_io
{

namespace
{

namespace reg = regiment_record;
constexpr int playerSlots = game_limits::armySlots;

void writeImportedHeader(Writer & writer, const CampaignForce & force)
{
    // Retain the original name, padding and grid when the regiment moves.
    Reader reader = force.source;
    auto record = decode<roster_file::RegimentRecord>(reader);

    if (!record)
    {
        writer.failed = true;
        return;
    }

    record->currentCompany = force.roster.currentCompany;
    record->companies = force.companies;
    record->companyMask = force.roster.mask;
    record->region = force.roster.region;
    record->actions = force.actions;
    write(writer, *record);
}

void writeRoster(Writer & writer, const Session & session, RosterSource source)
{
    const auto * force = source.force;
    const auto & roster = source.roster.get();
    const Reader & sideSource = session.armies.at(source.side).source;
    const Reader & packed = force != nullptr ? force->source : sideSource;

    if (packed.p != nullptr)
    {
        if (force == nullptr)
        {
            section(&writer, packed);
            return;
        }

        writeImportedHeader(writer, *force);
        writeRosterCompanies(writer, session, source, roster.mask);
        return;
    }

    const bool preset = source.kind(session) == RosterKind::Preset;
    const int count = force != nullptr ? force->companies : session.armies.at(source.side).companies;
    const unsigned present = preset ? 1 : roster.mask;
    const auto & name = force != nullptr ? force->name : session.regiment;
    roster_file::RegimentRecord record;
    std::copy_n(name.begin(), record.name.size(), record.name.begin());
    record.currentCompany = preset ? 0 : roster.currentCompany;
    record.companies = preset ? 1 : count;
    record.unknown2.front() = 1;
    record.companyMask = present;
    record.region = preset ? session.enemyRegion : roster.region;
    record.actions = force != nullptr ? force->actions : 1;

    // Fresh rosters have an empty strategic grid, even after tactical deployment.
    for (auto & strip : record.places)
    {
        strip.fill({.y = -2});
    }

    write(writer, record);
    writeRosterCompanies(writer, session, source, present);
}

bool readHuman(SaveReader & reader, Session & session, const Catalog & catalog, int side)
{
    const auto header = reader.remaining();
    Regiment army{};

    if (!readRegiment(&reader, &army, &catalog) || (army.detachmentCount == 0))
    {
        return false;
    }

    const auto cursor = storage::at(header, reg::cursor);
    const auto present = storage::at(header, reg::presence);

    if ((cursor >= 4) || ((present & binary::bit(cursor)) == 0U))
    {
        return false;
    }

    // Keep a view of the entire original roster for exact Quick Battle resaves.
    Reader & packed = session.armies.at(side).source;
    packed = {.p = header.data(), .left = header.size() - reader.left, .failed = false};
    session.armies.at(side).companies = army.companies;
    auto & roster = session.armies.at(side).roster;
    roster.mask = present;

    if (side == session.viewer)
    {
        session.view.report.labels = army.labels;
    }

    // Only the name prefix of each leader is restored into the editable roster.
    for (size_t i = 0; i < roster.leader.size(); i++)
    {
        std::copy_n(army.leaders.at(i).begin(), record_size::titleBytes, roster.leader.at(i).begin());
    }

    return restoreQuickDetachments(session, catalog, army, side);
}

} // namespace

void writeCampaignRosters(Writer & writer, const Session & session)
{
    put32(&writer, session.forceCount != 0 ? session.forceCount : 1);

    if (session.forceCount == 0)
    {
        writeRoster(writer, session, {.roster = session.armies.front().roster});
        return;
    }

    for (int i = 0; i < session.forceCount; i++)
    {
        const auto & force = session.forces.at(i);
        writeRoster(writer, session, {.roster = force.roster, .force = &force});
    }
}

void writeQuickRosters(Writer & writer, const Session & session)
{
    // Each presence word immediately precedes its roster. AI forces
    // appear only in the tactical records.
    for (int side = 0; side < playerSlots; side++)
    {
        const bool human = (side < session.armyCount) && isHuman(session, side);
        put32(&writer, static_cast<uint32_t>(human));

        if (human)
        {
            writeRoster(writer, session, {.roster = session.armies.at(side).roster, .side = side});
        }
    }
}

bool readQuickRosters(SaveReader & reader, Session & session, const Catalog & catalog)
{
    bool anyHuman = false;

    for (int side = 0; side < playerSlots; side++)
    {
        const unsigned human = dword(&reader);
        session.armies.at(side).human = human != 0U;

        if (human == 0U)
        {
            continue;
        }

        if (!anyHuman)
        {
            session.viewer = side;
        }

        anyHuman = true;

        if ((human > 1U) || !readHuman(reader, session, catalog, side))
        {
            return false;
        }
    }

    return anyHuman && !reader.failed;
}

} // namespace save_io
