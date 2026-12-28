#include "io/save/roster_company.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/session.hpp"
#include "io/save/roster_detachment.hpp"
#include "io/save/writer.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace save_io
{

RosterKind RosterSource::kind(const Session & session) const
{
    if (force != nullptr)
    {
        return RosterKind::Campaign;
    }

    return (session.flags & session_flag::quickBattle) != 0 ? RosterKind::QuickBattle : RosterKind::Preset;
}

namespace
{

namespace reg = regiment_record;

struct CompanySlots
{
    std::array<int, map_limits::detachmentSlots> indices{};
    size_t count{};
    unsigned mask{};
};

const auto & rosterCards(const Session & session, RosterSource source)
{
    const auto & sideCards = session.armies.at(source.side).cards;
    return source.force != nullptr ? source.force->cards : sideCards;
}

CompanySlots collectSlots(const Session & session, RosterSource source, int company)
{
    const auto & cards = rosterCards(session, source);
    const auto & companies = source.force != nullptr ? source.force->company : session.armies.at(source.side).company;
    CompanySlots slots;

    // The mask uses one-based roster slots, but records follow the compact card order.
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if ((cards.at(i) == nullptr) || std::cmp_not_equal(companies.at(i), company))
        {
            continue;
        }

        const int active = session.armies.at(source.side).slots.at(i);
        const int slot = source.force != nullptr ? source.force->slots.at(i) : active;
        slots.mask |= binary::bit(slot - 1);
        slots.indices.at(slots.count++) = i;
    }

    return slots;
}

void writeLabels(Writer & writer, const Session & session, RosterSource source, int company)
{
    if (source.kind(session) == RosterKind::QuickBattle)
    {
        put8(&writer, 1);
        put8(&writer, '1' + company);
        put8(&writer, 0);
        return;
    }

    const auto & labels = source.force != nullptr ? source.force->labels.at(company) : session.company;

    for (const auto & label : labels)
    {
        const std::string_view text{label.data()};
        put8(&writer, text.size());
        append(&writer, text.data(), text.size());
    }
}

void writeCompany(Writer & writer, const Session & session, RosterSource source, int company, const CompanySlots & slots)
{
    const auto & roster = source.roster.get();
    const auto nextSerial = roster.nextSerial.at(company);

    if ((source.force != nullptr) && !source.force->originals.at(company).bytes.empty())
    {
        // Imported labels and padding follow the company, not its previous slot.
        const auto & original = source.force->originals.at(company);
        auto header = original.bytes;
        header.at(original.header + reg::cursor) = roster.currentSlot.at(company);
        header.at(original.header + reg::count) = static_cast<uint8_t>(slots.count);
        header.at(original.header + reg::companyMask) = static_cast<uint8_t>(slots.mask);
        header.at(original.header + reg::serial) = nextSerial;
        append(&writer, header.data(), original.header + reg::companyBytes);
        return;
    }

    writeLabels(writer, session, source, company);
    const auto kind = source.kind(session);
    const bool preset = kind == RosterKind::Preset;
    const auto & leader = preset ? session.company_leader : roster.leader.at(company);
    append(&writer, leader.data(), reg::cursor);
    put8(&writer, preset ? 3 : roster.currentSlot.at(company));
    put8(&writer, slots.count);
    put32(&writer, slots.mask << binary::wordBits);
    append(&writer, std::span{leader}.subspan(reg::cursor).data(), reg::leaderTailBytes);
    put8(&writer, ((kind == RosterKind::Campaign) && (nextSerial != 0U)) ? nextSerial : slots.count + 1);
    put8(&writer, 0);
    put8(&writer, UINT8_MAX);
}

} // namespace

void writeRosterCompanies(Writer & writer, const Session & session, RosterSource source, unsigned present)
{
    const auto & cards = rosterCards(session, source);
    const auto kind = source.kind(session);

    for (int company = 0; company < 4; company++)
    {
        if ((present & binary::bit(company)) == 0U)
        {
            continue;
        }

        const auto slots = collectSlots(session, source, company);
        writeCompany(writer, session, source, company, slots);

        for (const int index : std::span{slots.indices}.first(slots.count))
        {
            writeRosterDetachment(writer, source.roster, *cards.at(index), index, kind);
        }
    }
}

} // namespace save_io
