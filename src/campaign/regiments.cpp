#include "fl/campaign/regiments.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include <cstdint>
#include <cstring>
#include <utility>

/* A newly awarded reward regiment has a template region byte. Its caller
   supplies the new location; imported player records are checked on load. */
bool readCampaignRegiment(CampaignRegiment * campaignRegiment, Reader * reader, const Catalogue * catalogue)
{
    Regiment army = {};
    const auto header = reader->remaining();
    const uint8_t * start = header.data();

    // Removing a company leaves the editor cursor on the vacant company slot.
    if (!readRegiment(reader, &army, catalogue) || (army.detachmentCount == 0) ||
        (storage::at(header, regiment_record::cursor) >= 4) || (storage::at(header, regiment_record::actions) > 1) ||
        (memchr(start, 0, record_size::titleBytes) == nullptr))
    {
        return false;
    }

    const auto bytes = header.first(header.size() - reader->left);
    *campaignRegiment = CampaignRegiment{
        .source = {bytes.begin(), bytes.end()},
        .actions = storage::at(header, regiment_record::actions),
        .companies = army.companies,
    };
    memcpy(campaignRegiment->name.data(), start, sizeof campaignRegiment->name);
    memcpy(campaignRegiment->labels.data(), army.labels.data(), sizeof campaignRegiment->labels);
    RegimentRoster * roster = &campaignRegiment->roster;
    roster->region = storage::at(header, regiment_record::region);
    roster->currentCompany = storage::at(header, regiment_record::cursor);
    roster->mask = storage::at(header, regiment_record::presence);

    for (int companySlot = 0; companySlot < 4; companySlot++)
    {
        if ((roster->mask & binary::bit(companySlot)) == 0U)
        {
            continue;
        }

        const auto record = header.subspan(army.companyOffset.at(companySlot));
        auto & original = campaignRegiment->originals.at(companySlot);
        original.header = record.front() + 2U + storage::at(record, record.front() + 1U);
        const auto prefix = record.first(original.header + regiment_record::companyBytes);
        original.bytes.assign(prefix.begin(), prefix.end());
    }

    memcpy(roster->currentDetachmentSlot.data(), army.cursor.data(), sizeof army.cursor);
    memcpy(roster->nextSerial.data(), army.nextSerial.data(), sizeof army.nextSerial);
    memcpy(roster->tail.data(), army.tail.data(), sizeof army.tail);
    memcpy(roster->experience.data(), army.experience.data(), sizeof army.experience);
    memcpy(roster->detachmentCommanders.data(), army.detachmentCommanders.data(), sizeof army.detachmentCommanders);
    memcpy(roster->serial.data(), army.serial.data(), sizeof army.serial);
    memcpy(roster->companyCommander.data(), army.companyCommanders.data(), sizeof army.companyCommanders);

    for (int i = 0; i < army.detachmentCount; i++)
    {
        const DetachmentCard * card = findDetachmentCard(catalogue, army.keys.at(i));
        const int company = army.company.at(i);

        if ((card == nullptr) || (army.strength.at(i) == 0U) || (army.experience.at(i) > 2) || (army.cursor.at(company) >= 4) ||
            (army.serial.at(i) == 0U) || (army.serial.at(i) >= army.nextSerial.at(company)))
        {
            return false;
        }

        for (int j = 0; j < i; j++)
        {
            if (std::cmp_equal(army.company.at(j), company) && (army.serial.at(j) == army.serial.at(i)))
            {
                return false;
            }
        }

        campaignRegiment->cards.at(i) = card;
        campaignRegiment->company.at(i) = army.company.at(i);
        campaignRegiment->detachmentSlots.at(i) = army.detachmentSlots.at(i);
        roster->strength.at(i) = army.strength.at(i);
        roster->status.at(i) = storage::at(header, army.detachmentRecordOffset.at(i) + transfer_record::status);
        roster->hasMissingUnits.at(i) =
            storage::at(header, army.detachmentRecordOffset.at(i) + transfer_record::hasMissingUnits);
        roster->live.at(i) = army.live.at(i);
    }

    return true;
}
