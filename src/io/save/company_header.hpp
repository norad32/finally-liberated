#pragma once

#include <optional>
#include <span>

struct MatchState;
struct Reader;

namespace save_io
{

struct Writer;

struct CompanyHeader
{
    unsigned detachmentCount;
    unsigned heading;
};

void writeCompanyHeader(Writer & writer, const MatchState & match, int side, int company, std::span<const int> detachments);
[[nodiscard]] std::optional<CompanyHeader>
readCompanyHeader(Reader & reader, const MatchState & match, unsigned company, unsigned compact);

} // namespace save_io
