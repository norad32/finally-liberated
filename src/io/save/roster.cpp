#include "io/save/roster.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/session.hpp"
#include "io/save/roster_company.hpp"
#include "io/save/roster_detachment.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace save_io
{

namespace
{

namespace reg = regiment_field;
constexpr int playerSlots = game_limits::armySlots;

void writeImportedHeader(Writer & writer, const CampaignForce & force)
{
    Reader reader = force.source;
    const auto base = reader.read(reg::bytes);

    if (!base)
    {
        writer.failed = true;
        return;
    }

    // Retain the original name, padding and grid when the regiment moves.
    append(&writer, base->data(), reg::cursor);
    put8(&writer, force.roster.current_company);
    put8(&writer, force.companies);
    append(&writer, base->subspan(reg::count + 1).data(), reg::presence - reg::count - 1);
    put8(&writer, force.roster.mask);
    put8(&writer, storage::at(*base, reg::presence + 1));
    put8(&writer, force.roster.region);
    put8(&writer, force.actions);
    append(&writer, base->subspan(reg::grid).data(), reg::gridBytes);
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
    append(&writer, name.data(), record_size::titleBytes);
    put8(&writer, 0);
    put8(&writer, preset ? 0 : roster.current_company);
    put8(&writer, preset ? 1 : count);
    put8(&writer, 1);
    put32(&writer, present << binary::wordBits);
    put8(&writer, preset ? session.enemy_region : roster.region);
    put8(&writer, force != nullptr ? force->actions : 1);

    // Fresh rosters have an empty strategic grid, even after tactical deployment.
    for (int i = 0; i < board::detachmentSlots * board::unitsPerCard; i++)
    {
        put32(&writer, 0);
        put32(&writer, -2);
        put32(&writer, 0);
        put32(&writer, 0);
    }

    writeRosterCompanies(writer, session, source, present);
}

bool readHuman(Reader & reader, MatchState & match, const Catalog & catalog, int side)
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
    Reader & packed = match.armies.at(side).source;
    packed = {.p = header.data(), .left = header.size() - reader.left, .failed = false};
    match.armies.at(side).companies = army.companies;
    auto & roster = match.armies.at(side).roster;
    roster.mask = present;

    if (side == match.owner)
    {
        match.report.labels = army.labels;
    }

    // Only the name prefix of each leader is restored into the editable roster.
    for (size_t i = 0; i < roster.leader.size(); i++)
    {
        std::copy_n(army.leaders.at(i).begin(), record_size::titleBytes, roster.leader.at(i).begin());
    }

    return restoreQuickDetachments(match, catalog, army, side);
}

} // namespace

void writeCampaignRosters(Writer & writer, const Session & session)
{
    put32(&writer, session.force_count != 0 ? session.force_count : 1);

    if (session.force_count == 0)
    {
        writeRoster(writer, session, {.roster = session.armies.front().roster});
        return;
    }

    for (int i = 0; i < session.force_count; i++)
    {
        const auto & force = session.forces.at(i);
        writeRoster(writer, session, {.roster = force.roster, .force = &force});
    }
}

void writeQuickRosters(Writer & writer, const Session & session)
{
    // Each presence word immediately precedes its roster. Computer forces
    // appear only in the tactical records.
    for (int side = 0; side < playerSlots; side++)
    {
        const bool human = (side < game_limits::armies) && isHuman(session, side);
        put32(&writer, static_cast<uint32_t>(human));

        if (human)
        {
            writeRoster(writer, session, {.roster = session.armies.at(side).roster, .side = side});
        }
    }
}

bool readQuickRosters(Reader & reader, MatchState & match, const Catalog & catalog)
{
    const unsigned first = dword(&reader);
    match.owner = first != 0U ? 0 : 1;

    if ((first > 1U) || ((first != 0U) && !readHuman(reader, match, catalog, 0)))
    {
        return false;
    }

    const unsigned second = dword(&reader);

    if ((second > 1U) || (first + second == 0U) || ((second != 0U) && !readHuman(reader, match, catalog, 1)))
    {
        return false;
    }

    match.armies.front().human = first != 0U;
    match.armies.at(1).human = second != 0U;

    for (int i = 2; i < playerSlots; i++)
    {
        if (dword(&reader) != 0U)
        {
            return false;
        }
    }

    return !reader.failed;
}

} // namespace save_io
