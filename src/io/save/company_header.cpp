#include "io/save/company_header.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <cstdint>
#include <optional>
#include <span>

namespace save_io
{

void writeCompanyHeader(Writer & writer, const Session & session, int side, int company, std::span<const int> detachments)
{
    battle_file::CompanyRecord record;
    record.detachments = static_cast<uint32_t>(detachments.size());
    record.index = company;
    // On a regional strip only the final detachment sets the company heading.
    record.heading = detachments.empty() ? 0 : session.armies.at(side).anchors.at(detachments.back()).facing;
    write(writer, record);
}

std::optional<CompanyHeader> readCompanyHeader(SaveReader & reader, const Session & session, unsigned company, unsigned compact)
{
    constexpr unsigned customRoster = session_flag::quickBattle | slot_rules::reinforcedFlag;
    const auto record = decode<battle_file::CompanyRecord>(reader);

    if (!record)
    {
        return std::nullopt;
    }

    const auto [count, index, unused, heading, unused2, unused3] = *record;
    const unsigned firstCompanyCount = (session.flags & session_flag::opening) != 0 ? 4 : 3;
    const bool preset = (session.forceCount == 0) && ((session.flags & customRoster) == 0);

    // A fresh battle retains gaps in the roster. A resave numbers the same
    // companies consecutively without changing the stored roster.
    if ((count > 4) || (preset && (count != (company == 0U ? firstCompanyCount : 0U))) ||
        ((index != company) && (index != compact)) || (heading > slot_rules::lastHeading) ||
        ((count == 0U) && (heading != 0U)) || (unused != decltype(unused){}) || (unused2 != decltype(unused2){}) ||
        (unused3 != 0U))
    {
        return std::nullopt;
    }

    return CompanyHeader{.detachmentCount = count, .heading = heading};
}

} // namespace save_io
