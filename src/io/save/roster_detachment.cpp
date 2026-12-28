#include "io/save/roster_detachment.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/region.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/session.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <cstdint>

namespace save_io
{

roster_file::DetachmentRecord
captureRosterDetachment(const RegimentRoster & roster, const DetachmentCard & card, int index, RosterKind kind)
{
    const bool campaign = kind == RosterKind::Campaign;
    const int startingExperience = kind == RosterKind::QuickBattle ? card.experience : 1;
    roster_file::DetachmentRecord record;
    record.experience = campaign ? roster.experience.at(index) : startingExperience;
    record.serial = kind == RosterKind::Preset ? index + 1 : roster.serial.at(index);
    std::copy_n(roster.detachmentCommanders.at(index).begin(), record.name.size(), record.name.begin());
    record.strength = campaign ? roster.strength.at(index) : card.count;
    const unsigned live = campaign ? roster.live.at(index) : regiment_record::liveUnits(card.count);
    record.live = {
        static_cast<uint8_t>(live >> binary::wordBits),
        static_cast<uint8_t>(live >> binary::byteBits),
        static_cast<uint8_t>(live),
    };
    record.card = card.key;
    record.status = roster.status.at(index);
    record.hasMissingUnits = roster.hasMissingUnits.at(index);
    record.home = roster.tail.at(index);
    return record;
}

bool restoreQuickBattleDetachments(LoadLog & log,
                                   Session & session,
                                   const Catalogue & catalogue,
                                   const Regiment & army,
                                   int armyIndex)
{
    Army & target = session.armies.at(armyIndex);
    auto & roster = session.armies.at(armyIndex).roster;

    for (int i = 0; i < army.detachmentCount; i++)
    {
        const DetachmentCard * card = findDetachmentCard(&catalogue, army.keys.at(i));

        if ((card == nullptr) || (card->count == 0))
        {
            return log.reject(LoadFailure::ContentMissing, "unknown detachment {}", army.keys.at(i));
        }

        if (!log.expect("units of a detachment", army.strength.at(i), card->count))
        {
            return false;
        }

        target.cards.at(i) = card;
        target.detachmentSlots.at(i) = army.detachmentSlots.at(i);
        target.company.at(i) = army.company.at(i);
        roster.serial.at(i) = army.serial.at(i);
        roster.detachmentCommanders.at(i) = army.detachmentCommanders.at(i);
    }

    return true;
}

} // namespace save_io
