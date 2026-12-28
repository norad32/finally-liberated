#include "io/save/transfer_list.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/roster_company.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace save_io
{

namespace
{

constexpr size_t homeOffset = regiment_record::companyBytes - 1;
constexpr int companySlots = 4;
constexpr int maxExperience = 2;

CompanyRecord & appendCompany(TransferList & list, std::span<const uint8_t> packed)
{
    // Both labels are length-prefixed. Preserve the original bytes, including
    // company commander padding and child records, even when the company moves to another company slot.
    auto & company = list.records.emplace_back();
    company.bytes.assign_range(packed);
    const size_t secondLabel = company.bytes.front() + 1U;
    company.header = secondLabel + 1U + company.bytes.at(secondLabel);
    return company;
}

bool validCompany(const Regiment & company)
{
    const auto nextSerial = company.nextSerial.front();

    if ((company.cursor.front() >= companySlots) || (nextSerial == 0U))
    {
        return false;
    }

    std::array<bool, UINT8_MAX + 1> seen{};

    for (int i = 0; i < company.detachmentCount; i++)
    {
        const auto serial = company.serial.at(i);

        if ((serial == 0U) || (serial >= nextSerial) || seen.at(serial) || (company.strength.at(i) == 0U) ||
            (company.experience.at(i) > maxExperience))
        {
            return false;
        }

        seen.at(serial) = true;
    }

    return true;
}

bool restoreCompany(const SavedRosterCompany & saved, TransferList & list, const Catalogue & catalogue)
{
    const auto bytes = encode(saved);
    Reader reader = readerOf(bytes);
    Regiment company{};

    if (!readRegionalCompany(&reader, &company, 0, bytes.data(), &catalogue) || !validCompany(company))
    {
        return false;
    }

    const auto & record = appendCompany(list, bytes);
    const auto home = record.bytes.at(record.header + homeOffset);
    return (home == UINT8_MAX) || (home < map_limits::regionCount);
}

bool restoreLooseDetachments(std::span<const roster_file::DetachmentRecord> saved,
                             DetachmentList & loose,
                             const Catalogue & catalogue)
{
    if (saved.size() > loose.records.size())
    {
        return false;
    }

    loose.count = static_cast<unsigned>(saved.size());

    for (size_t i = 0; i < saved.size(); i++)
    {
        const auto & record = saved.subspan(i).front();
        const auto bytes = encode(record);
        Reader reader = readerOf(bytes);

        if (!readDetachment(&reader, nullptr, 0, 0, nullptr, &catalogue) || (record.experience > maxExperience) ||
            (record.strength == 0U))
        {
            return false;
        }

        std::ranges::copy(bytes, loose.records.at(i).begin());
    }

    return true;
}

} // namespace

bool captureTransferList(const Session & session, SavedCampaign & saved)
{
    for (const auto & company : session.transferList.records)
    {
        Reader reader = readerOf(company.bytes);
        auto record = decode<SavedRosterCompany>(reader);

        if (!record)
        {
            return false;
        }

        saved.transferList.push_back(std::move(*record));
    }

    const auto & loose = session.transferDetachments;

    for (const auto & bytes : std::span{loose.records}.first(loose.count))
    {
        Reader reader = readerOf(bytes);
        const auto record = decode<roster_file::DetachmentRecord>(reader);

        if (!record)
        {
            return false;
        }

        saved.looseDetachments.push_back(*record);
    }

    return true;
}

bool restoreTransferList(const SavedCampaign & saved, Session & session, const Catalogue & catalogue)
{
    return (saved.transferList.size() <= game_limits::transferListEntries) &&
           std::ranges::all_of(saved.transferList,
                               [&](const auto & company)
                               { return restoreCompany(company, session.transferList, catalogue); }) &&
           restoreLooseDetachments(saved.looseDetachments, session.transferDetachments, catalogue);
}

} // namespace save_io

bool transfer_list::storeCompany(Session & session, int companySlot)
{
    if (session.transferList.records.size() >= game_limits::transferListEntries)
    {
        return false;
    }

    auto & campaignRegiment = session.campaignRegiments.at(session.campaignRegimentIndex);
    campaignRegiment.cards = session.armies.front().cards;
    campaignRegiment.company = session.armies.front().company;
    campaignRegiment.detachmentSlots = session.armies.front().detachmentSlots;
    const save_io::RosterSource source{.roster = session.armies.front().roster, .campaignRegiment = &campaignRegiment};
    auto companies = save_io::captureRosterCompanies(session, source, binary::bit(companySlot));

    if (!companies || companies->empty())
    {
        return false;
    }

    // The transfer lock belongs to the company header, not its last child.
    companies->front().company.home = session.armies.front().roster.region;
    save_io::appendCompany(session.transferList, save_io::encode(companies->front()));
    return true;
}
