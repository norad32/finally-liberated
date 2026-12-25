#pragma once

struct Catalog;
struct MatchState;
struct Reader;
struct Session;

namespace save_io
{

struct Writer;

void writeCampaignRosters(Writer & writer, const Session & session);
void writeQuickRosters(Writer & writer, const Session & session);
[[nodiscard]] bool readQuickRosters(Reader & reader, MatchState & match, const Catalog & catalog);

} // namespace save_io
