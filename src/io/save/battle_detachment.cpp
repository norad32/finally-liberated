#include "io/save/battle_detachment.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/unit.hpp"
#include "fl/session.hpp"
#include "io/save/battle_unit.hpp"
#include "io/save/detachment_header.hpp"
#include "io/save/format.hpp"
#include "io/save/writer.hpp"
#include <optional>

namespace save_io
{

namespace
{

DetachmentContext detachmentContext(const Session & session, int side, int index)
{
    return {.side = side, .index = index, .experience = detachmentExperience(&session, side, index)};
}

bool checkOrders(const Session & session, bool shared, int side, const DetachmentHeader & header, bool actionable)
{
    const bool spent = (header.flags & slot_rules::spent) != 0U;

    if (header.count == 0)
    {
        return spent;
    }

    // In shared rounds a finished detachment can have unused allowances,
    // and either side can have detachments waiting for another activation.
    if (shared)
    {
        return true;
    }

    if ((side != session.turn) && ((session.round > 1) || (side < session.turn)))
    {
        return spent;
    }

    return !spent || !actionable;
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

std::optional<int> readBattleDetachment(Reader & reader,
                                        Session & session,
                                        const Catalog & catalog,
                                        Random & rng,
                                        DetachmentSlot slot,
                                        bool shared)
{
    const auto context = detachmentContext(session, slot.side, slot.index);
    const auto header = readDetachmentHeader(reader, session, catalog, context, slot.rosterIndex);

    if (!header)
    {
        return std::nullopt;
    }

    bool actionable = false;
    int unitSlot = 0;

    for (const auto & run : header->runs)
    {
        for (unsigned j = 0; j < run.live; j++)
        {
            if (!readUnit(reader, session, catalog, rng, *run.type, context, unitSlot++))
            {
                return std::nullopt;
            }

            const Unit & unit = session.units.at(session.count - 1);
            actionable = actionable || (unit.uses != 0) || (unit.movement != 0);
        }
    }

    if (!checkOrders(session, shared, slot.side, *header, actionable))
    {
        return std::nullopt;
    }

    // Quick Battle deploys every purchase. A first-turn manual save can
    // already have casualties, including ones without wrecks.
    return (session.flags & match_flag::quickBattle) != 0 ? header->missingUnitPoints() : 0;
}

} // namespace save_io
