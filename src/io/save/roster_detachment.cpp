#include "io/save/roster_detachment.hpp"
#include "fl/battle.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/session.hpp"
#include "io/save/writer.hpp"
#include <utility>

namespace save_io
{

void writeRosterDetachment(Writer & writer,
                           const PlayerRoster & roster,
                           const DetachmentCard & card,
                           int index,
                           RosterKind kind)
{
    const bool campaign = kind == RosterKind::Campaign;
    const int startingExperience = kind == RosterKind::QuickBattle ? card.experience : 1;
    put8(&writer, campaign ? roster.experience.at(index) : startingExperience);
    put8(&writer, kind == RosterKind::Preset ? index + 1 : roster.serial.at(index));
    append(&writer, roster.names.at(index).data(), record_size::titleBytes);
    put8(&writer, campaign ? roster.strength.at(index) : card.count);

    // Only the three-byte survivor mask is big-endian. The card key is little-endian.
    const unsigned live = campaign ? roster.live.at(index) : regiment_field::liveUnits(card.count);
    put8(&writer, live >> binary::wordBits);
    put8(&writer, live >> binary::byteBits);
    put8(&writer, live);
    put16(&writer, card.key);
    put8(&writer, roster.status.at(index));
    put8(&writer, roster.understrength.at(index));
    put8(&writer, roster.tail.at(index));
}

bool restoreQuickDetachments(MatchState & match, const Catalog & catalog, const Regiment & army, int side)
{
    auto & cards = side != 0 ? match.opponent : match.local;
    auto & roster = match.roster.at(side);

    for (int i = 0; i < army.detachmentCount; i++)
    {
        // The purchased roster is full strength. Casualties belong to the tactical list.
        const DetachmentCard * card = findDetachmentCard(&catalog, army.keys.at(i));

        if ((card == nullptr) || (card->count == 0) || std::cmp_not_equal(card->count, army.strength.at(i)))
        {
            return false;
        }

        cards.at(i) = card;

        if (side != 0)
        {
            match.enemyDetachmentSlot.at(i) = army.slots.at(i);
        }
        else
        {
            match.localDetachmentSlot.at(i) = army.slots.at(i);
        }

        match.detachmentCompany.at(side).at(i) = army.company.at(i);
        roster.serial.at(i) = army.serial.at(i);
        roster.names.at(i) = army.names.at(i);
    }

    return true;
}

} // namespace save_io
