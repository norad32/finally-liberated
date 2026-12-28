#include "io/save/battle_detachment.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/unit.hpp"
#include "fl/session.hpp"
#include "io/save/battle_unit.hpp"
#include "io/save/detachment_header.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <optional>

namespace save_io
{

namespace
{

DetachmentContext detachmentContext(const Session & session, int side, int index)
{
    return {.side = side, .index = index, .experience = detachmentExperience(session, side, index)};
}

} // namespace

void writeBattleDetachment(Writer & writer, const Session & session, int side, int index, const DetachmentCard & card)
{
    if (!writeDetachmentHeader(writer, session, detachmentContext(session, side, index), card))
    {
        writer.failed = true;
        return;
    }

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if ((unit.side == side) && (unit.detachment == index) && !unit.detached)
        {
            writeUnit(writer, unit);
        }
    }
}

std::optional<int>
readBattleDetachment(SaveReader & reader, Session & session, const Catalog & catalog, Random & rng, DetachmentSlot slot)
{
    const auto context = detachmentContext(session, slot.side, slot.index);
    const auto header = readDetachmentHeader(reader, session, catalog, context, slot.rosterIndex);

    if (!header)
    {
        return std::nullopt;
    }

    int unitSlot = 0;

    for (const auto & run : header->runs)
    {
        for (unsigned j = 0; j < run.live; j++)
        {
            const Place place{reader, "unit", unitSlot + 1};

            if (!readUnit(reader, session, catalog, rng, *run.type, context, unitSlot++))
            {
                return std::nullopt;
            }
        }
    }

    // A detachment without units has nothing left to do.
    if (header->count == 0)
    {
        session.armies.at(slot.side).detachmentFlags.at(slot.index) |= detachment_flag::spent;
    }

    // Quick Battle deploys every purchase. A first-turn manual save can
    // already have casualties, including ones without wrecks.
    return (session.flags & session_flag::quickBattle) != 0 ? header->missingUnitPoints() : 0;
}

} // namespace save_io
