#pragma once

#include <optional>
#include <span>

struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

struct CompanyHeader
{
    unsigned detachmentCount;
    unsigned heading;
};

void writeCompanyHeader(Writer & writer, const Session & session, int side, int company, std::span<const int> detachments);
[[nodiscard]] std::optional<CompanyHeader>
readCompanyHeader(SaveReader & reader, const Session & session, unsigned company, unsigned compact);

} // namespace save_io
