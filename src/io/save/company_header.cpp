#include "io/save/company_header.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace save_io
{

void writeCompanyHeader(Writer & writer, const Session & session, int side, int company, std::span<const int> detachments)
{
    constexpr size_t leadingPadding = 8;
    constexpr size_t trailingPadding = 14;

    // On a regional strip only the final detachment sets the company heading.
    const int heading = detachments.empty() ? 0 : session.armies.at(side).anchors.at(detachments.back()).facing;
    put32(&writer, static_cast<uint32_t>(detachments.size()));
    put32(&writer, company);
    append(&writer, nullptr, leadingPadding);
    put32(&writer, heading);
    append(&writer, nullptr, trailingPadding);
}

std::optional<CompanyHeader> readCompanyHeader(SaveReader & reader, const Session & session, unsigned company, unsigned compact)
{
    constexpr unsigned customRoster = session_flag::quickBattle | slot_rules::reinforcedFlag;
    const unsigned count = dword(&reader);
    const unsigned index = dword(&reader);
    const unsigned firstCompanyCount = (session.flags & session_flag::opening) != 0 ? 4 : 3;
    const bool preset = (session.forceCount == 0) && ((session.flags & customRoster) == 0);

    // A fresh battle retains gaps in the roster. A resave numbers the same
    // companies consecutively without changing the stored roster.
    if ((count > 4) || (preset && (count != (company == 0U ? firstCompanyCount : 0U))) ||
        ((index != company) && (index != compact)) || (dword(&reader) != 0U) || (dword(&reader) != 0U))
    {
        return std::nullopt;
    }

    const unsigned heading = dword(&reader);

    if ((heading > slot_rules::lastHeading) || ((count == 0U) && (heading != 0U)) || (dword(&reader) != 0U) ||
        (dword(&reader) != 0U) || (dword(&reader) != 0U) || (word(&reader) != 0U))
    {
        return std::nullopt;
    }

    return CompanyHeader{.detachmentCount = count, .heading = heading};
}

} // namespace save_io
