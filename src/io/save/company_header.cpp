#include "io/save/company_header.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include <cstdint>
#include <optional>
#include <span>

namespace save_io
{

battle_file::CompanyRecord
captureCompanyHeader(const Session & session, int armyIndex, int company, std::span<const int> detachments)
{
    battle_file::CompanyRecord record;
    record.detachments = static_cast<uint32_t>(detachments.size());
    record.index = company;
    // On a regional strip only the final detachment sets the company heading.
    record.facing = detachments.empty() ? 0 : session.armies.at(armyIndex).anchors.at(detachments.back()).facing;
    return record;
}

std::optional<CompanyHeader> restoreCompanyHeader(LoadLog & log,
                                                  const battle_file::CompanyRecord & record,
                                                  const Session & session,
                                                  unsigned company,
                                                  unsigned compact)
{
    constexpr unsigned customRoster = session_flag::quickBattle | slot_rules::reinforcedFlag;
    const auto [count, index, unused, facing, unused2, unused3] = record;
    const unsigned firstCompanyCount = (session.flags & session_flag::opening) != 0 ? 4 : 3;
    const bool preset = (session.campaignRegimentCount == 0) && ((session.flags & customRoster) == 0);

    // A fresh battle retains gaps in the roster. A resave numbers the same
    // companies consecutively without changing the stored roster.
    if (!log.inRange("detachments", count, 0, 4) ||
        (preset && !log.expect("detachments", count, company == 0U ? firstCompanyCount : 0U)) ||
        ((index != company) && !log.expect("company number", index, compact)) ||
        !log.inRange("heading", facing, 0, count == 0U ? 0 : slot_rules::lastFacing))
    {
        return std::nullopt;
    }

    if ((unused != decltype(unused){}) || (unused2 != decltype(unused2){}) || (unused3 != 0U))
    {
        log.reject(LoadFailure::Damaged, "unused values aren't 0");
        return std::nullopt;
    }

    return CompanyHeader{.detachmentCount = count, .facing = facing};
}

} // namespace save_io
