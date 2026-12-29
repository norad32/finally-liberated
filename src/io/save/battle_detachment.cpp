#include "io/save/battle_detachment.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/battle_unit.hpp"
#include "io/save/detachment_header.hpp"
#include "io/save/load_log.hpp"
#include <cstddef>
#include <optional>

namespace save_io
{

namespace
{

DetachmentContext detachmentContext(const Session & session, int armyIndex, int index)
{
    return {.armyIndex = armyIndex, .index = index, .experience = detachmentExperience(session, armyIndex, index)};
}

} // namespace

std::optional<SavedDetachment> captureDetachment(const Session & session, int armyIndex, int index, const DetachmentCard & card)
{
    const auto header = captureDetachmentHeader(session, detachmentContext(session, armyIndex, index), card);

    if (!header)
    {
        return std::nullopt;
    }

    SavedDetachment saved{.detachment = *header};

    for (int i = 0; i < session.count; i++)
    {
        const Unit & unit = session.units.at(i);

        if ((unit.armyIndex == armyIndex) && (unit.detachment == index) && !unit.detached)
        {
            saved.units.push_back(captureUnit(unit));
        }
    }

    return saved;
}

bool restoreDetachment(LoadLog & log,
                       const SavedDetachment & saved,
                       Session & session,
                       const Catalogue & catalogue,
                       Random & random,
                       DetachmentSlot detachmentSlot)
{
    const auto context = detachmentContext(session, detachmentSlot.armyIndex, detachmentSlot.index);
    const auto header = restoreDetachmentHeader(log, saved.detachment, session, catalogue, context, detachmentSlot.rosterIndex);

    if (!header)
    {
        return false;
    }

    size_t unitSlot = 0;

    for (const auto & run : header->runs)
    {
        for (unsigned j = 0; j < run.live; j++)
        {
            const Place place{log, "unit", static_cast<int>(unitSlot) + 1};

            if ((unitSlot >= saved.units.size()) ||
                !restoreUnit(
                    log, saved.units.at(unitSlot), session, catalogue, random, *run.type, context, static_cast<int>(unitSlot)))
            {
                return false;
            }

            unitSlot++;
        }
    }

    if (header->count == 0)
    {
        session.armies.at(detachmentSlot.armyIndex).detachmentFlags.at(detachmentSlot.index) |= detachment_flag::done;
    }

    return true;
}

} // namespace save_io
