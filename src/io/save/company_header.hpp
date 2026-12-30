#pragma once

#include "fl/io/save/battle_file.hpp"
#include <optional>
#include <span>

struct Session;

namespace save_io
{

class LoadLog;

struct CompanyHeader
{
    unsigned detachmentCount;
    unsigned facing;
};

[[nodiscard]] battle_file::CompanyRecord
captureCompanyHeader(const Session & session, int armyIndex, int company, std::span<const int> detachments);
[[nodiscard]] std::optional<CompanyHeader> restoreCompanyHeader(LoadLog & log,
                                                                const battle_file::CompanyRecord & record,
                                                                const Session & session,
                                                                unsigned company,
                                                                unsigned compact);

} // namespace save_io
