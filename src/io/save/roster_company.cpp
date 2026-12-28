#include "io/save/roster_company.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/limits.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/roster_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "fl/session.hpp"
#include "io/save/roster_detachment.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace save_io
{

RosterKind RosterSource::kind(const Session & session) const
{
    if (campaignRegiment != nullptr)
    {
        return RosterKind::Campaign;
    }

    return (session.flags & session_flag::quickBattle) != 0 ? RosterKind::QuickBattle : RosterKind::Preset;
}

namespace
{

struct CompanySlots
{
    std::array<int, map_limits::detachmentSlots> indices{};
    size_t count{};
    unsigned mask{};
};

const auto & rosterCards(const Session & session, RosterSource source)
{
    const auto & armyCards = session.armies.at(source.armyIndex).cards;
    return source.campaignRegiment != nullptr ? source.campaignRegiment->cards : armyCards;
}

CompanySlots collectDetachmentSlots(const Session & session, RosterSource source, int company)
{
    const auto & cards = rosterCards(session, source);
    const auto & companies =
        source.campaignRegiment != nullptr ? source.campaignRegiment->company : session.armies.at(source.armyIndex).company;
    CompanySlots detachmentSlots;

    // The mask uses one-based detachment slots, but records follow the compact card order.
    for (int i = 0; i < board::detachmentSlots; i++)
    {
        if ((cards.at(i) == nullptr) || std::cmp_not_equal(companies.at(i), company))
        {
            continue;
        }

        const int active = session.armies.at(source.armyIndex).detachmentSlots.at(i);
        const int detachmentSlot = source.campaignRegiment != nullptr ? source.campaignRegiment->detachmentSlots.at(i) : active;
        detachmentSlots.mask |= binary::bit(detachmentSlot - 1);
        detachmentSlots.indices.at(detachmentSlots.count++) = i;
    }

    return detachmentSlots;
}

std::array<std::string, 2> captureLabels(const Session & session, RosterSource source, int company)
{
    if (source.kind(session) == RosterKind::QuickBattle)
    {
        return {std::string(1, static_cast<char>('1' + company)), {}};
    }

    const auto & labels = source.campaignRegiment != nullptr ? source.campaignRegiment->labels.at(company) : session.company;
    return {labels.front().data(), labels.back().data()};
}

std::optional<SavedRosterCompany>
captureCompany(const Session & session, RosterSource source, int company, const CompanySlots & detachmentSlots)
{
    SavedRosterCompany saved;
    roster_file::CompanyRecord & record = saved.company;
    const auto & roster = source.roster.get();
    const auto nextSerial = roster.nextSerial.at(company);

    if ((source.campaignRegiment != nullptr) && !source.campaignRegiment->originals.at(company).bytes.empty())
    {
        // Imported labels and padding follow the company, not its previous company slot.
        const auto & original = source.campaignRegiment->originals.at(company);
        Reader bytes = readerOf(original.bytes);
        RecordReader imported{bytes};
        imported.text(saved.labels.front());
        imported.text(saved.labels.back());
        imported(record);

        if (bytes.failed)
        {
            return std::nullopt;
        }

        record.currentDetachmentSlot = roster.currentDetachmentSlot.at(company);
        record.detachments = static_cast<uint8_t>(detachmentSlots.count);
        record.detachmentSlotMask = static_cast<uint8_t>(detachmentSlots.mask);
        record.nextSerial = nextSerial;
        return saved;
    }

    saved.labels = captureLabels(session, source, company);
    const auto kind = source.kind(session);
    const bool preset = kind == RosterKind::Preset;
    const auto companyCommander = std::span{preset ? session.companyCommander : roster.companyCommander.at(company)};
    std::ranges::copy(companyCommander.first(record.companyCommander.size()), record.companyCommander.begin());
    std::ranges::copy(companyCommander.subspan(record.companyCommander.size()), record.companyCommanderTail.begin());
    record.currentDetachmentSlot = preset ? 3 : roster.currentDetachmentSlot.at(company);
    record.detachments = static_cast<uint8_t>(detachmentSlots.count);
    record.detachmentSlotMask = static_cast<uint8_t>(detachmentSlots.mask);
    record.nextSerial =
        static_cast<uint8_t>(((kind == RosterKind::Campaign) && (nextSerial != 0U)) ? nextSerial : detachmentSlots.count + 1);
    record.home = UINT8_MAX;
    return saved;
}

} // namespace

std::optional<std::vector<SavedRosterCompany>>
captureRosterCompanies(const Session & session, RosterSource source, unsigned present)
{
    std::vector<SavedRosterCompany> companies;
    const auto & cards = rosterCards(session, source);
    const auto kind = source.kind(session);

    for (int company = 0; company < 4; company++)
    {
        if ((present & binary::bit(company)) == 0U)
        {
            continue;
        }

        const auto detachmentSlots = collectDetachmentSlots(session, source, company);
        auto saved = captureCompany(session, source, company, detachmentSlots);

        if (!saved)
        {
            return std::nullopt;
        }

        for (const int index : std::span{detachmentSlots.indices}.first(detachmentSlots.count))
        {
            saved->detachments.push_back(captureRosterDetachment(source.roster, *cards.at(index), index, kind));
        }

        companies.push_back(std::move(*saved));
    }

    return companies;
}

} // namespace save_io
