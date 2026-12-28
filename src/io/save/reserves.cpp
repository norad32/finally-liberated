#include "io/save/reserves.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/regions.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/io/save.hpp"
#include "fl/session.hpp"
#include "io/save/roster_company.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace save_io
{

namespace
{

namespace reg = regiment_record;
constexpr size_t homeOffset = reg::companyBytes - 1;
constexpr int companySlots = 4;
constexpr int maxExperience = 2;

CompanyRecord & appendCompany(ReserveList & list, std::span<const uint8_t> packed)
{
    // Both labels are length-prefixed. Preserve the original bytes, including
    // leader padding and child records, even when the company changes slots.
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

bool readCompany(SaveReader & reader, ReserveList & list, const Catalog & catalog)
{
    const auto start = reader.remaining();
    Regiment company{};

    if (!readRegionalCompany(&reader, &company, 0, start.data(), &catalog) || !validCompany(company))
    {
        return false;
    }

    const auto & record = appendCompany(list, start.first(start.size() - reader.left));
    const auto home = record.bytes.at(record.header + homeOffset);
    return (home == UINT8_MAX) || (home < map_limits::regionCount);
}

bool readLooseDetachments(SaveReader & reader, DetachmentList & loose, const Catalog & catalog)
{
    loose.count = dword(&reader);

    if (reader.failed || (loose.count > loose.records.size()))
    {
        return false;
    }

    // Loose detachments have no parent company's serial sequence.
    for (auto & record : std::span{loose.records}.first(loose.count))
    {
        const auto item = reader.remaining();

        if (!readDetachment(&reader, nullptr, 0, 0, nullptr, &catalog) || (item.front() > maxExperience) ||
            (storage::at(item, reserve_record::strength) == 0U))
        {
            return false;
        }

        std::ranges::copy(item.first(record.size()), record.begin());
    }

    return true;
}

} // namespace

void writeReserves(Writer & writer, const Session & session)
{
    const auto & companies = session.reserves.records;
    put32(&writer, companies.size());

    for (const auto & company : companies)
    {
        append(&writer, company.bytes.data(), company.bytes.size());
    }

    const auto & loose = session.reserve_detachments;
    put32(&writer, loose.count);
    append(&writer, loose.records.data(), game_limits::detachmentBytes * loose.count);
}

bool readReserves(SaveReader & reader, Session & session, const Catalog & catalog)
{
    const unsigned count = dword(&reader);

    if (reader.failed || (count > game_limits::reserveEntries))
    {
        return false;
    }

    for (unsigned i = 0; i < count; i++)
    {
        if (!readCompany(reader, session.reserves, catalog))
        {
            return false;
        }
    }

    return readLooseDetachments(reader, session.reserve_detachments, catalog);
}

} // namespace save_io

bool reserve::storeCompany(Session & session, int slot)
{
    if (session.reserves.records.size() >= game_limits::reserveEntries)
    {
        return false;
    }

    namespace reg = regiment_record;
    constexpr size_t capacity = (2 * record_size::titleBytes) + reg::companyBytes + (4 * reg::detachmentBytes);
    save_io::Writer writer{capacity};
    auto & force = session.forces.at(session.force_index);
    force.cards = session.armies.front().cards;
    force.company = session.armies.front().company;
    force.slots = session.armies.front().slots;
    const save_io::RosterSource source{.roster = session.armies.front().roster, .force = &force};
    save_io::writeRosterCompanies(writer, session, source, binary::bit(slot));

    if (writer.failed)
    {
        return false;
    }

    const File packed = writer.contents();
    auto & company = save_io::appendCompany(session.reserves, packed.contents());
    // The transfer lock belongs to the company header, not its last child.
    company.bytes.at(company.header + save_io::homeOffset) = session.armies.front().roster.region;
    return true;
}
